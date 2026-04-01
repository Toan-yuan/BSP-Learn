// SPDX-License-Identifier: GPL-2.0
/*
 * Linux 以太网驱动模板（SoC MAC）：netdev_ops、NAPI、TX/RX DMA 环、IRQ、ethtool、phylink、PM、OF。
 * MMIO/描述符为占位。含中文要点注释，全文行数多于「纯代码 400～500 行」；删注释即可收紧。
 * 建议内核 5.10+ LTS（phylink、dma、pm 等与下文一致）。
 */

#include <linux/bitops.h>
#include <linux/clk.h>
#include <linux/dma-mapping.h>
#include <linux/etherdevice.h>
#include <linux/ethtool.h>
#include <linux/interrupt.h>
#include <linux/module.h>
#include <linux/netdevice.h>
#include <linux/of.h>
#include <linux/of_net.h>
#include <linux/of_mdio.h>
#include <linux/platform_device.h>
#include <linux/pm.h>
#include <linux/skbuff.h>
#include <linux/string.h>

#include <linux/phy/phylink.h>
#include <linux/phy.h>

#define TEMPLATE_TX_RING_SIZE	256
#define TEMPLATE_RX_RING_SIZE	256
#define TEMPLATE_PKT_BUF_SZ	PAGE_SIZE
#define TEMPLATE_NAPI_WEIGHT	64

/* 虚构 MMIO：对照手册改为真实偏移与位定义 */
#define MAC_CTRL		0x00
#define MAC_INT_EN		0x04
#define MAC_INT_STS		0x08
#define MAC_TX_KICK		0x0C
#define MAC_RX_PTR_LO		0x10
#define MAC_RX_PTR_HI		0x14

#define INT_RX_DONE		BIT(0)
#define INT_TX_DONE		BIT(1)

/* 描述符布局因芯片而异；OWN 位区分 CPU/硬件归属 */
struct template_desc {
	u32 status;
	u32 buf_addr_lo;
	u32 buf_addr_hi;
	u32 len;
#define DESC_OWN_HW	BIT(31)
#define DESC_RX_ERR	BIT(30)
};

/* TX/RX 环：连续描述符 + head/tail；TX 在 xmit 入队、完成中断回收；RX 在 NAPI 上交协议栈 */
struct template_ring {
	struct template_desc *desc;
	dma_addr_t dma;
	unsigned int size;
	unsigned int head, tail;
};

/* netdev_priv；贯穿 probe/open/irq/napi */
struct template_priv {
	void __iomem *regs;
	struct net_device *ndev;
	struct device *dev;

	struct clk *clk_mac;

	struct template_ring tx_ring;
	struct template_ring rx_ring;
	struct sk_buff **tx_skb;
	dma_addr_t *tx_dma;
	void **rx_skb;
	dma_addr_t *rx_dma;

	int irq;

	struct napi_struct napi;

	struct phylink *phylink;
	struct phylink_config pl_config;
	phy_interface_t phy_iface;

	unsigned int ring_tx;		/* DTS: tx-ring-size，在 setup 中使用 */
	unsigned int ring_rx;

	/* 私有计数 -> ndo_get_stats64（对应原 net_device_stats 语义） */
	unsigned long stats_rx_packets;
	unsigned long stats_rx_bytes;
	unsigned long stats_tx_packets;
	unsigned long stats_tx_bytes;
	unsigned long stats_rx_errors;
	unsigned long stats_tx_errors;
	unsigned long stats_rx_dropped;
	unsigned long stats_tx_dropped;
};

static inline u32 mac_readl(struct template_priv *priv, u32 off)
{
	return readl(priv->regs + off);
}

static inline void mac_writel(struct template_priv *priv, u32 val, u32 off)
{
	writel(val, priv->regs + off);
}

static void template_free_ring(struct template_priv *priv, bool is_tx)
{
	struct template_ring *ring = is_tx ? &priv->tx_ring : &priv->rx_ring;
	int i;

	if (!ring->desc)
		return;

	if (is_tx && priv->tx_skb) {
		for (i = 0; i < ring->size; i++) {
			if (priv->tx_skb[i]) {
				dma_unmap_single(priv->dev, priv->tx_dma[i],
						 priv->tx_skb[i]->len, DMA_TO_DEVICE);
				dev_kfree_skb(priv->tx_skb[i]);
				priv->tx_skb[i] = NULL;
			}
		}
	}

	if (!is_tx && priv->rx_skb) {
		for (i = 0; i < ring->size; i++) {
			if (priv->rx_skb[i]) {
				dma_unmap_single(priv->dev, priv->rx_dma[i],
						 TEMPLATE_PKT_BUF_SZ, DMA_FROM_DEVICE);
				dev_kfree_skb(priv->rx_skb[i]);
				priv->rx_skb[i] = NULL;
			}
		}
	}

	dma_free_coherent(priv->dev,
			  ring->size * sizeof(struct template_desc),
			  ring->desc, ring->dma);
	ring->desc = NULL;
	ring->dma = 0;
}

/* RX：分配相干描述符环、每槽 skb+dma_map、交环基址给 MAC */
static int template_setup_rx_ring(struct template_priv *priv)
{
	struct template_ring *ring = &priv->rx_ring;
	int i;

	ring->size = priv->ring_rx ? priv->ring_rx : TEMPLATE_RX_RING_SIZE;
	ring->desc = dma_alloc_coherent(priv->dev,
					ring->size * sizeof(struct template_desc),
					&ring->dma, GFP_KERNEL);
	if (!ring->desc)
		return -ENOMEM;

	priv->rx_skb = devm_kcalloc(priv->dev, ring->size, sizeof(*priv->rx_skb),
				    GFP_KERNEL);
	priv->rx_dma = devm_kcalloc(priv->dev, ring->size, sizeof(*priv->rx_dma),
				    GFP_KERNEL);
	if (!priv->rx_skb || !priv->rx_dma)
		return -ENOMEM;

	for (i = 0; i < ring->size; i++) {
		struct sk_buff *skb = netdev_alloc_skb_ip_align(priv->ndev,
								TEMPLATE_PKT_BUF_SZ);
		dma_addr_t mapping;

		if (!skb)
			return -ENOMEM;

		mapping = dma_map_single(priv->dev, skb->data, TEMPLATE_PKT_BUF_SZ,
					 DMA_FROM_DEVICE);
		if (dma_mapping_error(priv->dev, mapping)) {
			dev_kfree_skb(skb);
			return -ENOMEM;
		}

		priv->rx_skb[i] = skb;
		priv->rx_dma[i] = mapping;

		ring->desc[i].buf_addr_lo = lower_32_bits(mapping);
		ring->desc[i].buf_addr_hi = upper_32_bits(mapping);
		ring->desc[i].len = TEMPLATE_PKT_BUF_SZ;
		ring->desc[i].status = DESC_OWN_HW;
	}

	ring->head = 0;
	ring->tail = 0;

	mac_writel(priv, lower_32_bits(ring->dma), MAC_RX_PTR_LO);
	mac_writel(priv, upper_32_bits(ring->dma), MAC_RX_PTR_HI);

	return 0;
}

static int template_setup_tx_ring(struct template_priv *priv)
{
	struct template_ring *ring = &priv->tx_ring;

	ring->size = priv->ring_tx ? priv->ring_tx : TEMPLATE_TX_RING_SIZE;
	ring->desc = dma_alloc_coherent(priv->dev,
					ring->size * sizeof(struct template_desc),
					&ring->dma, GFP_KERNEL);
	if (!ring->desc)
		return -ENOMEM;

	priv->tx_skb = devm_kcalloc(priv->dev, ring->size, sizeof(*priv->tx_skb),
				    GFP_KERNEL);
	priv->tx_dma = devm_kcalloc(priv->dev, ring->size, sizeof(*priv->tx_dma),
				    GFP_KERNEL);
	if (!priv->tx_skb || !priv->tx_dma)
		return -ENOMEM;

	memset(ring->desc, 0, ring->size * sizeof(struct template_desc));
	ring->head = ring->tail = 0;
	return 0;
}

/* NAPI：中断里 napi_schedule；poll 在软中断里批量收包，减轻中断风暴 */
static int template_napi_poll(struct napi_struct *napi, int budget)
{
	struct template_priv *priv = container_of(napi, struct template_priv, napi);
	struct template_ring *ring = &priv->rx_ring;
	int work = 0;

	while (work < budget) {
		struct template_desc *d = &ring->desc[ring->tail];
		struct sk_buff *skb;
		dma_addr_t mapping;
		int len;

		if (d->status & DESC_OWN_HW)
			break;

		if (d->status & DESC_RX_ERR) {
			priv->stats_rx_errors++;
			goto reuse;
		}

		skb = priv->rx_skb[ring->tail];
		mapping = priv->rx_dma[ring->tail];
		len = d->len & 0xFFFF;

		dma_unmap_single(priv->dev, mapping, TEMPLATE_PKT_BUF_SZ,
				 DMA_FROM_DEVICE);

		skb_put(skb, len);
		skb->protocol = eth_type_trans(skb, priv->ndev);
		priv->stats_rx_packets++;
		priv->stats_rx_bytes += len;
		netif_receive_skb(skb);

		/* 重新分配该槽 skb */
		skb = netdev_alloc_skb_ip_align(priv->ndev, TEMPLATE_PKT_BUF_SZ);
		if (!skb) {
			priv->stats_rx_dropped++;
			/* 严重情况：可停机或延迟重试；模板简化为跳过该槽 */
			goto reuse;
		}

		mapping = dma_map_single(priv->dev, skb->data, TEMPLATE_PKT_BUF_SZ,
					 DMA_FROM_DEVICE);
		if (dma_mapping_error(priv->dev, mapping)) {
			dev_kfree_skb(skb);
			priv->stats_rx_dropped++;
			goto reuse;
		}

		priv->rx_skb[ring->tail] = skb;
		priv->rx_dma[ring->tail] = mapping;
		d->buf_addr_lo = lower_32_bits(mapping);
		d->buf_addr_hi = upper_32_bits(mapping);
		d->len = TEMPLATE_PKT_BUF_SZ;

reuse:
		d->status = DESC_OWN_HW;
		ring->tail = (ring->tail + 1) % ring->size;
		work++;
	}

	if (work < budget) {
		napi_complete_done(napi, work);
		mac_writel(priv, mac_readl(priv, MAC_INT_EN) | INT_RX_DONE,
			   MAC_INT_EN);
	}

	return work;
}

static irqreturn_t template_irq(int irq, void *data)
{
	struct template_priv *priv = data;
	u32 status = mac_readl(priv, MAC_INT_STS);

	if (!(status & (INT_RX_DONE | INT_TX_DONE)))
		return IRQ_NONE;

	if (status & INT_RX_DONE) {
		mac_writel(priv, mac_readl(priv, MAC_INT_EN) & ~INT_RX_DONE,
			   MAC_INT_EN);
		mac_writel(priv, INT_RX_DONE, MAC_INT_STS);
		napi_schedule(&priv->napi);
	}

	if (status & INT_TX_DONE) {
		mac_writel(priv, INT_TX_DONE, MAC_INT_STS);
		while (priv->tx_ring.tail != priv->tx_ring.head) {
			struct template_desc *td =
				&priv->tx_ring.desc[priv->tx_ring.tail];
			struct sk_buff *skb = priv->tx_skb[priv->tx_ring.tail];

			if (td->status & DESC_OWN_HW)
				break;
			if (skb) {
				dma_unmap_single(priv->dev,
						 priv->tx_dma[priv->tx_ring.tail],
						 skb->len, DMA_TO_DEVICE);
				dev_kfree_skb_any(skb);
				priv->tx_skb[priv->tx_ring.tail] = NULL;
			}
			priv->tx_ring.tail = (priv->tx_ring.tail + 1) %
					     priv->tx_ring.size;
		}
		if (netif_queue_stopped(priv->ndev))
			netif_wake_queue(priv->ndev);
	}

	return IRQ_HANDLED;
}

static int template_open(struct net_device *ndev)
{
	struct template_priv *priv = netdev_priv(ndev);
	int err;

	err = clk_prepare_enable(priv->clk_mac);
	if (err)
		return err;

	err = template_setup_tx_ring(priv);
	if (err)
		goto err_clk;

	err = template_setup_rx_ring(priv);
	if (err)
		goto err_tx;

	napi_enable(&priv->napi);
	err = request_irq(priv->irq, template_irq, IRQF_SHARED, ndev->name, priv);
	if (err)
		goto err_rx;

	err = phylink_start(priv->phylink);
	if (err)
		goto err_irq;

	mac_writel(priv, INT_RX_DONE | INT_TX_DONE, MAC_INT_EN);
	mac_writel(priv, 1, MAC_CTRL);

	netif_start_queue(ndev);
	return 0;

err_irq:
	free_irq(priv->irq, priv);
	napi_disable(&priv->napi);
err_rx:
	template_free_ring(priv, false);
err_tx:
	template_free_ring(priv, true);
err_clk:
	clk_disable_unprepare(priv->clk_mac);
	return err;
}

static int template_stop(struct net_device *ndev)
{
	struct template_priv *priv = netdev_priv(ndev);

	netif_stop_queue(ndev);
	napi_disable(&priv->napi);

	phylink_stop(priv->phylink);

	mac_writel(priv, 0, MAC_INT_EN);
	mac_writel(priv, 0, MAC_CTRL);

	free_irq(priv->irq, priv);

	template_free_ring(priv, false);
	template_free_ring(priv, true);

	clk_disable_unprepare(priv->clk_mac);
	return 0;
}

/* ndo_start_xmit：dma_map、填描述符、kick；环满 NETDEV_TX_BUSY + stop_queue，完成里 wake */
static netdev_tx_t template_start_xmit(struct sk_buff *skb,
				     struct net_device *ndev)
{
	struct template_priv *priv = netdev_priv(ndev);
	struct template_ring *ring = &priv->tx_ring;
	unsigned int idx = ring->head;
	struct template_desc *d;
	dma_addr_t mapping;

	if (((ring->head + 1) % ring->size) == ring->tail) {
		netif_stop_queue(ndev);
		priv->stats_tx_dropped++;
		return NETDEV_TX_BUSY;
	}

	mapping = dma_map_single(priv->dev, skb->data, skb->len, DMA_TO_DEVICE);
	if (dma_mapping_error(priv->dev, mapping)) {
		dev_kfree_skb(skb);
		priv->stats_tx_dropped++;
		return NETDEV_TX_OK;
	}

	d = &ring->desc[idx];
	d->buf_addr_lo = lower_32_bits(mapping);
	d->buf_addr_hi = upper_32_bits(mapping);
	d->len = skb->len;
	d->status = DESC_OWN_HW;

	priv->tx_skb[idx] = skb;
	priv->tx_dma[idx] = mapping;

	ring->head = (ring->head + 1) % ring->size;
	priv->stats_tx_packets++;
	priv->stats_tx_bytes += d->len & 0xFFFF;

	mac_writel(priv, 1, MAC_TX_KICK);

	return NETDEV_TX_OK;
}

static void template_set_rx_mode(struct net_device *ndev)
{
	(void)ndev; /* 按 flags / mc 配置混杂与哈希过滤 */
}

/* ndo_get_stats64：替代旧 net_device_stats，供 ip -s / sysfs 等统一读取 */
static void template_get_stats64(struct net_device *ndev,
				 struct rtnl_link_stats64 *s)
{
	struct template_priv *priv = netdev_priv(ndev);

	s->rx_packets = priv->stats_rx_packets;
	s->tx_packets = priv->stats_tx_packets;
	s->rx_bytes = priv->stats_rx_bytes;
	s->tx_bytes = priv->stats_tx_bytes;
	s->rx_errors = priv->stats_rx_errors;
	s->tx_errors = priv->stats_tx_errors;
	s->rx_dropped = priv->stats_rx_dropped;
	s->tx_dropped = priv->stats_tx_dropped;
}

static const struct net_device_ops template_netdev_ops = {
	.ndo_open		= template_open,
	.ndo_stop		= template_stop,
	.ndo_start_xmit		= template_start_xmit,
	.ndo_get_stats64	= template_get_stats64,
	.ndo_set_rx_mode	= template_set_rx_mode,
	.ndo_validate_addr	= eth_validate_addr,
	.ndo_set_mac_address	= eth_mac_addr,
};

/* ethtool：驱动名/版本、环参数、链路能力（经 phylink 转发） */
static void template_get_drvinfo(struct net_device *ndev,
				 struct ethtool_drvinfo *info)
{
	strscpy(info->driver, "template_mac", sizeof(info->driver));
	strscpy(info->version, "0.1", sizeof(info->version));
	strscpy(info->bus_info, dev_name(ndev->dev.parent), sizeof(info->bus_info));
}

static void template_get_ringparam(struct net_device *ndev,
				   struct ethtool_ringparam *ring)
{
	ring->rx_max_pending = TEMPLATE_RX_RING_SIZE;
	ring->tx_max_pending = TEMPLATE_TX_RING_SIZE;
	ring->rx_pending = TEMPLATE_RX_RING_SIZE;
	ring->tx_pending = TEMPLATE_TX_RING_SIZE;
}

static int template_get_link_ksettings(struct net_device *ndev,
				       struct ethtool_link_ksettings *cmd)
{
	struct template_priv *priv = netdev_priv(ndev);

	return phylink_ethtool_ksettings_get(priv->phylink, cmd);
}

static int template_set_link_ksettings(struct net_device *ndev,
				       const struct ethtool_link_ksettings *cmd)
{
	struct template_priv *priv = netdev_priv(ndev);

	return phylink_ethtool_ksettings_set(priv->phylink, cmd);
}

static const struct ethtool_ops template_ethtool_ops = {
	.get_drvinfo		= template_get_drvinfo,
	.get_link		= ethtool_op_get_link,
	.get_ringparam		= template_get_ringparam,
	.get_link_ksettings	= template_get_link_ksettings,
	.set_link_ksettings	= template_set_link_ksettings,
};

/* phylink：PHY 协商 + MAC 接口模式；mac_link_up/down 同步 carrier 与 MAC 时钟域 */
static void template_mac_config(struct phylink_config *config, unsigned int mode,
				const struct phylink_link_settings *settings)
{
	(void)config;
	(void)mode;
	(void)settings;
}

static void template_mac_link_down(struct phylink_config *config,
				   unsigned int mode, phy_interface_t interface)
{
	(void)mode;
	(void)interface;
	netif_carrier_off(container_of(config, struct template_priv, pl_config)->ndev);
}

static void template_mac_link_up(struct phylink_config *config, unsigned int mode,
				 phy_interface_t interface,
				 struct phy_link_state *state)
{
	struct template_priv *priv = container_of(config, struct template_priv,
						  pl_config);

	(void)mode;
	(void)interface;
	netif_carrier_on(priv->ndev);
}

static const struct phylink_mac_ops template_phylink_mac_ops = {
	.mac_config		= template_mac_config,
	.mac_link_down		= template_mac_link_down,
	.mac_link_up		= template_mac_link_up,
};

/* 系统休眠：detach + stop；恢复：open + attach。可扩展 runtime PM */
static int template_suspend(struct device *dev)
{
	struct net_device *ndev = dev_get_drvdata(dev);

	if (netif_running(ndev)) {
		netif_device_detach(ndev);
		template_stop(ndev);
	}
	return 0;
}

static int template_resume(struct device *dev)
{
	struct net_device *ndev = dev_get_drvdata(dev);

	if (netif_running(ndev)) {
		template_open(ndev);
		netif_device_attach(ndev);
	}
	return 0;
}

static const struct dev_pm_ops template_pm_ops = {
	SET_SYSTEM_SLEEP_PM_OPS(template_suspend, template_resume)
};

/* OF：compatible；reg/irq/clocks；phy-handle 或 fixed-link；MAC 地址属性 */
static const struct of_device_id template_of_match[] = {
	{ .compatible = "vendor,soc-ethernet" },
	{ }
};
MODULE_DEVICE_TABLE(of, template_of_match);

static int template_probe(struct platform_device *pdev)
{
	struct device *dev = &pdev->dev;
	struct net_device *ndev;
	struct template_priv *priv;
	struct phylink *pl;
	int err;

	ndev = devm_alloc_etherdev(dev, sizeof(*priv));
	if (!ndev)
		return -ENOMEM;

	priv = netdev_priv(ndev);
	priv->ring_tx = TEMPLATE_TX_RING_SIZE;
	priv->ring_rx = TEMPLATE_RX_RING_SIZE;
	of_property_read_u32(dev->of_node, "tx-ring-size", &priv->ring_tx);
	of_property_read_u32(dev->of_node, "rx-ring-size", &priv->ring_rx);

	priv->ndev = ndev;
	priv->dev = dev;
	SET_NETDEV_DEV(ndev, dev);
	platform_set_drvdata(pdev, ndev);

	priv->regs = devm_platform_ioremap_resource(pdev, 0);
	if (IS_ERR(priv->regs))
		return PTR_ERR(priv->regs);

	priv->irq = platform_get_irq(pdev, 0);
	if (priv->irq < 0)
		return priv->irq;

	priv->clk_mac = devm_clk_get(dev, "mac");
	if (IS_ERR(priv->clk_mac))
		return PTR_ERR(priv->clk_mac);

	err = dma_set_mask_and_coherent(dev, DMA_BIT_MASK(32));
	if (err)
		return err;

	if (of_get_phy_mode(dev->of_node, &priv->phy_iface))
		priv->phy_iface = PHY_INTERFACE_MODE_RMII;

	priv->pl_config.dev = dev;
	priv->pl_config.type = PHYLINK_NETDEV;

	pl = phylink_create(&priv->pl_config, of_fwnode_handle(dev->of_node),
			    priv->phy_iface, &template_phylink_mac_ops);
	if (IS_ERR(pl))
		return PTR_ERR(pl);
	priv->phylink = pl;

	err = phylink_of_phy_connect(pl, dev->of_node, 0);
	if (err) {
		phylink_destroy(pl);
		return err;
	}

	ndev->netdev_ops = &template_netdev_ops;
	ndev->ethtool_ops = &template_ethtool_ops;
	ndev->priv_flags |= IFF_LIVE_ADDR_CHANGE;
	ndev->features |= NETIF_F_SG | NETIF_F_HW_CSUM_MASK;
	ndev->hw_features = ndev->features;

	netif_napi_add(ndev, &priv->napi, template_napi_poll, TEMPLATE_NAPI_WEIGHT);

	err = of_get_ethdev_address(dev->of_node, ndev);
	if (err)
		eth_hw_addr_random(ndev);

	err = register_netdev(ndev);
	if (err) {
		netif_napi_del(&priv->napi);
		phylink_disconnect_phy(pl);
		phylink_destroy(pl);
		return err;
	}

	dev_info(dev, "template ethernet registered, %pM\n", ndev->dev_addr);
	return 0;
}

static int template_remove(struct platform_device *pdev)
{
	struct net_device *ndev = platform_get_drvdata(pdev);
	struct template_priv *priv = netdev_priv(ndev);

	unregister_netdev(ndev);
	phylink_disconnect_phy(priv->phylink);
	phylink_destroy(priv->phylink);
	netif_napi_del(&priv->napi);
	return 0;
}

static struct platform_driver template_driver = {
	.probe	= template_probe,
	.remove	= template_remove,
	.driver = {
		.name		= "template_mac",
		.of_match_table	= template_of_match,
		.pm		= &template_pm_ops,
	},
};

module_platform_driver(template_driver);

/* DTS 要点：compatible；reg/irq/clocks="mac"；phy-mode + phy-handle 或 fixed-link；
 * local-mac-address；tx-ring-size/rx-ring-size；MDIO 子节点挂 PHY。 */

MODULE_AUTHOR("Template");
MODULE_DESCRIPTION("Linux Ethernet driver template for embedded SoC");
MODULE_LICENSE("GPL");
