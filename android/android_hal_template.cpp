/**
 * android_hal_template.cpp
 *
 * Android 12+ AIDL HAL 实现模板（系统级 / Treble 参考）
 *
 * 说明：
 * - 教学与工程脚手架用途；按实际 AOSP 分支、分区（vendor/system_ext）调整 Android.bp 与 SELinux。
 * - AIDL 编译后生成 BnIHal / BpIHal 等；本文件演示业务逻辑与硬件封装，Bn* 继承在集成时接上。
 * - Treble：稳定 AIDL（@VintfStability）+ VINTF manifest + 版本化 package，保证跨 OTA 兼容。
 */

// =============================================================================
// 【1】IHal.aidl 内容参考（应放在独立 .aidl 文件中）
// 路径示例: hardware/interfaces/hal/aidl/vendor/example/hardware/hal/IHal.aidl
// 关键概念：@VintfStability 表示 Stable AIDL，纳入 VINTF，跨 OTA 不可随意改 ABI。
// =============================================================================
// // @VintfStability — 以下为 AIDL 源文件语义示意（此处用 // 避免 C 嵌套块注释）
// package vendor.example.hardware.hal;
// import vendor.example.hardware.hal.IHalCallback;
// @VintfStability
// interface IHal {
//     const int VERSION = 1;
//     int openDevice();
//     void closeDevice();
//     int readConfig(out byte[] buffer, int length);
//     int writeConfig(in byte[] buffer);
//     void registerCallback(in IHalCallback callback);
//     void unregisterCallback(in IHalCallback callback);
//     boolean isReadyForSuspend();
// }
//
// =============================================================================
// 【2】IHalCallback.aidl 内容参考
// hardware/interfaces/hal/aidl/vendor/example/hardware/hal/IHalCallback.aidl
// =============================================================================
// package vendor.example.hardware.hal;
// @VintfStability
// oneway interface IHalCallback {
//     void onEvent(int eventType, int arg);
//     void onError(int errorCode, @nullable String message);
// }
//
// =============================================================================
// 【6】VINTF device manifest 片段（XML，按产品裁剪）
// =============================================================================
// <!--
// <manifest version="1.0" type="device">
//   <hal format="aidl">
//     <name>vendor.example.hardware.hal</name>
//     <version>1</version>
//     <fqname>vendor.example.hardware.hal.IHal/default</fqname>
//   </hal>
// </manifest>
// -->
//
// =============================================================================
// 【7】init.rc 片段
// =============================================================================
// service vendor.example.hardware.hal-default \
//     /vendor/bin/hw/vendor.example.hardware.hal-service
//     class hal
//     user system
//     group system
//     capabilities BLOCK_SUSPEND
//     interface aidl vendor.example.hardware.hal.IHal/default
//     oneshot
//
// on boot
//     start vendor.example.hardware.hal-default
//
// Lazy HAL 示例：interface aidl ... 同上，配合懒加载策略。

#include <errno.h>
#include <fcntl.h>
#include <string.h>
#include <sys/ioctl.h>
#include <unistd.h>

#include <algorithm>
#include <atomic>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include <android-base/logging.h>
#include <android-base/unique_fd.h>
#include <binder/IPCThreadState.h>
#include <binder/IServiceManager.h>
#include <binder/ProcessState.h>
#include <utils/String16.h>
#include <utils/StrongPointer.h>

// 集成 AIDL C++ 后端时取消注释（路径以 aidl_interface 生成为准）：
// #include <vendor/example/hardware/hal/BnHal.h>

// -----------------------------------------------------------------------------
// AIDL HAL 集成检查清单（中文，系统侧常见步骤）
// 1) 在 hardware/interfaces/... 定义 Stable AIDL，并通过 aidl_interface 生成 Bn/Bp。
// 2) device manifest 声明 <hal format="aidl"> 与 fqname，与矩阵（compatibility_matrix）一致。
// 3) init.rc 启动 native 服务，interface aidl 行与注册实例名一致。
// 4) SELinux：hal 进程、Binder 属性、设备/sysfs 节点分别授权。
// 5) 耗时操作勿阻塞 Binder 线程；回调用 oneway 时注意重入与对象生命周期。
// 6) 电源：suspend 前停止 DMA/事务；向框架暴露 isReadyForSuspend 或与 PM 协作。
// -----------------------------------------------------------------------------

namespace vendor {
namespace example {
namespace hardware {
namespace hal {

// -----------------------------------------------------------------------------
// 关键概念（中文）
// - HAL：隔离 Framework 与内核/BSP，接口通过 VINTF 声明、版本冻结。
// - AIDL HAL（Android 12+ 推荐）：与系统服务同一套 IPC 描述，可选 Cpp / NDK / Rust 后端。
// - Binder：事务在 Binder 线程池执行；耗时操作应转工作线程，避免阻塞 IPC。
// - defaultServiceManager()：注册后客户端通过名称获取；名称需与 manifest fqname 一致。
// -----------------------------------------------------------------------------

constexpr const char* kDeviceNodePath = "/dev/example_hal";
constexpr const char* kSysfsPowerPath = "/sys/class/example_hal/power_state";
// 与 VINTF / ServiceManager 注册名一致（示例）
constexpr const char* kServiceInstanceName =
    "vendor.example.hardware.hal.IHal/default";

#define EXAMPLE_HAL_IOC_MAGIC 'h'
#define EXAMPLE_HAL_IOC_RESET _IO(EXAMPLE_HAL_IOC_MAGIC, 1)
#define EXAMPLE_HAL_IOC_GET_VER _IOR(EXAMPLE_HAL_IOC_MAGIC, 2, int)

// -----------------------------------------------------------------------------
// 【3】硬件访问封装：字符设备 + ioctl + sysfs
// 原则：权限、重试、错误码映射集中在 HAL，禁止 Framework 直接打开设备节点。
// -----------------------------------------------------------------------------
class HardwareAccess {
 public:
  HardwareAccess() = default;
  ~HardwareAccess() { Close(); }

  bool Open() {
    std::lock_guard<std::mutex> lock(mu_);
    if (fd_.get() >= 0) return true;
    android::base::unique_fd fd(
        TEMP_FAILURE_RETRY(open(kDeviceNodePath, O_RDWR | O_CLOEXEC)));
    if (fd.get() < 0) {
      PLOG(ERROR) << "HardwareAccess: open " << kDeviceNodePath;
      return false;
    }
    fd_ = std::move(fd);
    LOG(INFO) << "HardwareAccess: opened";
    return true;
  }

  void Close() {
    std::lock_guard<std::mutex> lock(mu_);
    fd_.reset();
  }

  bool IsOpen() const {
    std::lock_guard<std::mutex> lock(mu_);
    return fd_.get() >= 0;
  }

  bool IoctlReset() {
    std::lock_guard<std::mutex> lock(mu_);
    if (fd_.get() < 0) {
      LOG(ERROR) << "IoctlReset: not open";
      return false;
    }
    if (TEMP_FAILURE_RETRY(ioctl(fd_.get(), EXAMPLE_HAL_IOC_RESET)) < 0) {
      PLOG(ERROR) << "EXAMPLE_HAL_IOC_RESET";
      return false;
    }
    return true;
  }

  bool IoctlGetVersion(int* out_ver) {
    if (!out_ver) return false;
    std::lock_guard<std::mutex> lock(mu_);
    if (fd_.get() < 0) return false;
    int ver = 0;
    if (TEMP_FAILURE_RETRY(ioctl(fd_.get(), EXAMPLE_HAL_IOC_GET_VER, &ver)) < 0) {
      PLOG(ERROR) << "EXAMPLE_HAL_IOC_GET_VER";
      return false;
    }
    *out_ver = ver;
    return true;
  }

  static bool ReadSysfsString(const char* path, std::string* out) {
    if (!path || !out) return false;
    android::base::unique_fd fd(TEMP_FAILURE_RETRY(open(path, O_RDONLY | O_CLOEXEC)));
    if (fd.get() < 0) {
      PLOG(WARNING) << "ReadSysfsString: open " << path;
      return false;
    }
    char buf[128] = {};
    ssize_t n = TEMP_FAILURE_RETRY(read(fd.get(), buf, sizeof(buf) - 1));
    if (n < 0) {
      PLOG(ERROR) << "ReadSysfsString: read";
      return false;
    }
    *out = std::string(buf, static_cast<size_t>(n));
    return true;
  }

  static bool WriteSysfsString(const char* path, const std::string& value) {
    if (!path) return false;
    android::base::unique_fd fd(TEMP_FAILURE_RETRY(open(path, O_WRONLY | O_CLOEXEC)));
    if (fd.get() < 0) {
      PLOG(WARNING) << "WriteSysfsString: open " << path;
      return false;
    }
    ssize_t n = TEMP_FAILURE_RETRY(write(fd.get(), value.data(), value.size()));
    if (n < 0 || static_cast<size_t>(n) != value.size()) {
      PLOG(ERROR) << "WriteSysfsString: write";
      return false;
    }
    return true;
  }

 private:
  mutable std::mutex mu_;
  android::base::unique_fd fd_;
};

// -----------------------------------------------------------------------------
// 【10】电源 / Suspend 感知
// 进入 suspend 前应：停 DMA、刷完队列、释放唤醒源；可与内核 PM 通知或 uevent 联动。
// 此处用原子标志 + 在途操作计数表达「是否可休眠」契约，供 isReadyForSuspend() 查询。
// -----------------------------------------------------------------------------
class SuspendAware {
 public:
  void SetSuspendImminent(bool imminent) {
    suspend_imminent_.store(imminent, std::memory_order_release);
    LOG(INFO) << "SuspendAware: imminent=" << imminent;
  }

  bool IsSuspendImminent() const {
    return suspend_imminent_.load(std::memory_order_acquire);
  }

  bool IsReadyForSuspend(const HardwareAccess& hw) const {
    if (IsSuspendImminent()) return false;
    if (hw.IsOpen() && active_ops_.load(std::memory_order_acquire) > 0) {
      return false;
    }
    return true;
  }

  void BeginOp() { active_ops_.fetch_add(1, std::memory_order_acq_rel); }
  void EndOp() {
    int v = active_ops_.fetch_sub(1, std::memory_order_acq_rel) - 1;
    if (v < 0) LOG(FATAL) << "SuspendAware: active_ops underflow";
  }

 private:
  std::atomic<bool> suspend_imminent_{false};
  std::atomic<int> active_ops_{0};
};

// -----------------------------------------------------------------------------
// 【9】回调机制：对应 IHalCallback；真实工程替换为 AIDL 生成的 sp<IHalCallback>
// 客户端传入的 Binder 代理应保存在 wp<> 或 sp<> 中，跨进程时注意死亡通知。
// -----------------------------------------------------------------------------
class IHalCallbackSink {
 public:
  virtual ~IHalCallbackSink() = default;
  virtual void OnEvent(int eventType, int arg) = 0;
  virtual void OnError(int errorCode, const std::string& message) = 0;
};

class CallbackRegistry {
 public:
  void Register(const std::shared_ptr<IHalCallbackSink>& cb) {
    if (!cb) {
      LOG(WARNING) << "CallbackRegistry: null callback";
      return;
    }
    std::lock_guard<std::mutex> lock(mu_);
    callbacks_.push_back(cb);
    LOG(INFO) << "CallbackRegistry: count=" << callbacks_.size();
  }

  void Unregister(const std::shared_ptr<IHalCallbackSink>& cb) {
    std::lock_guard<std::mutex> lock(mu_);
    callbacks_.erase(std::remove(callbacks_.begin(), callbacks_.end(), cb),
                      callbacks_.end());
    LOG(INFO) << "CallbackRegistry: count=" << callbacks_.size();
  }

  void FireEvent(int eventType, int arg) {
    std::vector<std::shared_ptr<IHalCallbackSink>> copy;
    {
      std::lock_guard<std::mutex> lock(mu_);
      copy = callbacks_;
    }
    for (const auto& c : copy) {
      if (c) c->OnEvent(eventType, arg);
    }
  }

  void FireError(int code, const std::string& msg) {
    std::vector<std::shared_ptr<IHalCallbackSink>> copy;
    {
      std::lock_guard<std::mutex> lock(mu_);
      copy = callbacks_;
    }
    for (const auto& c : copy) {
      if (c) c->OnError(code, msg);
    }
  }

 private:
  std::mutex mu_;
  std::vector<std::shared_ptr<IHalCallbackSink>> callbacks_;
};

// -----------------------------------------------------------------------------
// 【2】HAL 服务实现类：集成时改为 class HalService : public BnHal { ... }
// 每个 Binder 事务应快速返回；重活投递到内部线程池（此处从略，仅保留钩子思路）。
// -----------------------------------------------------------------------------
class HalService /* : public BnHal */ {
 public:
  int OpenDevice() {
    suspend_.BeginOp();
    const bool ok = hw_.Open();
    suspend_.EndOp();
    if (!ok) {
      LOG(ERROR) << "HalService::OpenDevice failed";
      callbacks_.FireError(-EIO, "openDevice");
      return -EIO;
    }
    callbacks_.FireEvent(1 /* EVT_OPEN */, 0);
    return 0;
  }

  void CloseDevice() {
    suspend_.BeginOp();
    hw_.Close();
    suspend_.EndOp();
    callbacks_.FireEvent(2 /* EVT_CLOSE */, 0);
  }

  int ReadConfig(std::vector<uint8_t>* buffer, int length) {
    if (!buffer || length <= 0) {
      LOG(ERROR) << "ReadConfig: EINVAL";
      return -EINVAL;
    }
    if (suspend_.IsSuspendImminent()) {
      LOG(WARNING) << "ReadConfig: EBUSY (suspend)";
      return -EBUSY;
    }
    suspend_.BeginOp();
    if (!hw_.IsOpen()) {
      suspend_.EndOp();
      return -ENODEV;
    }
    int ver = 0;
    if (!hw_.IoctlGetVersion(&ver)) {
      suspend_.EndOp();
      callbacks_.FireError(-EIO, "IoctlGetVersion");
      return -EIO;
    }
    buffer->assign(static_cast<size_t>(length), 0);
    (*buffer)[0] = static_cast<uint8_t>(ver & 0xFF);
    suspend_.EndOp();
    return 0;
  }

  int WriteConfig(const std::vector<uint8_t>& data) {
    (void)data;
    if (!hw_.IsOpen()) return -ENODEV;
    suspend_.BeginOp();
    const bool ok = hw_.IoctlReset();
    suspend_.EndOp();
    if (!ok) {
      callbacks_.FireError(-EIO, "writeConfig/reset");
      return -EIO;
    }
    return 0;
  }

  void RegisterCallback(const std::shared_ptr<IHalCallbackSink>& cb) {
    callbacks_.Register(cb);
  }

  void UnregisterCallback(const std::shared_ptr<IHalCallbackSink>& cb) {
    callbacks_.Unregister(cb);
  }

  bool IsReadyForSuspend() const { return suspend_.IsReadyForSuspend(hw_); }

  void SetSuspendImminentForTest(bool v) { suspend_.SetSuspendImminent(v); }

 private:
  HardwareAccess hw_;
  SuspendAware suspend_;
  CallbackRegistry callbacks_;
};

// -----------------------------------------------------------------------------
// 【4】【5】Binder 线程池 + 向 ServiceManager 注册（libbinder / Cpp 后端典型写法）
// Android 12+ 若使用 NDK 后端，见文件末尾注释中的 ABinderProcess_* / AServiceManager_addService。
// -----------------------------------------------------------------------------
static int RegisterHalBinderService(const android::sp<android::IBinder>& binder) {
  android::sp<android::IServiceManager> sm = android::defaultServiceManager();
  if (sm == nullptr) {
    LOG(ERROR) << "defaultServiceManager null";
    return -ENODEV;
  }
  const android::status_t st =
      sm->addService(android::String16(kServiceInstanceName), binder, false);
  if (st != android::OK) {
    LOG(ERROR) << "addService failed: " << st;
    return -EPERM;
  }
  LOG(INFO) << "Registered: " << kServiceInstanceName;
  return 0;
}

static void InitBinderThreadPool() {
  android::ProcessState::self()->setThreadPoolMaxThreadCount(4);
  android::ProcessState::self()->startThreadPool();
  LOG(INFO) << "Binder thread pool max=4";
}

}  // namespace hal
}  // namespace hardware
}  // namespace example
}  // namespace vendor

// -----------------------------------------------------------------------------
// main：【8】日志初始化 + 注册 + join 线程池
// android::base::LOG：与 logd 对接，级别受属性与 InitLogging 影响。
// -----------------------------------------------------------------------------
int main(int argc, char** argv) {
  (void)argc;
  android::base::InitLogging(argv, android::base::LogdLogger(android::LOG_INFO));
  LOG(INFO) << "vendor.example.hardware.hal service (AIDL template) starting";

  using namespace vendor::example::hardware::hal;

  auto svc = std::make_shared<HalService>();
  (void)svc;

  // 真实实现：BnHal 子类包装 HalService，在 AIDL 生成方法里转调 OpenDevice 等。
  android::sp<android::BBinder> placeholder_binder = new android::BBinder();
  if (RegisterHalBinderService(placeholder_binder) != 0) {
    LOG(ERROR) << "Registration failed";
    return EXIT_FAILURE;
  }

  InitBinderThreadPool();

  std::string pstate;
  if (HardwareAccess::ReadSysfsString(kSysfsPowerPath, &pstate)) {
    LOG(INFO) << "sysfs power_state: " << pstate;
  } else {
    LOG(INFO) << "sysfs optional path missing (expected on reference tree)";
  }

  LOG(INFO) << "Joining Binder thread pool...";
  android::IPCThreadState::self()->joinThreadPool();
  LOG(ERROR) << "joinThreadPool returned";
  return EXIT_FAILURE;
}

// =============================================================================
// Android.bp 提示（注释）
// =============================================================================
// aidl_interface {
//     name: "vendor.example.hardware.hal-V1",
//     srcs: ["hardware/interfaces/hal/aidl/**/*.aidl"],
//     stability: "vintf",
//     backend: { cpp: { enabled: true }, ndk: { enabled: true } },
// }
// cc_binary {
//     name: "vendor.example.hardware.hal-service",
//     srcs: ["android_hal_template.cpp"],
//     shared_libs: ["libbase", "libbinder", "libutils", "liblog", "...-V1-cpp"],
//     vendor: true,
// }
//
// =============================================================================
// Android 12+ NDK Binder 注册伪代码（与 libbinder 二选一，依分区/VNDK）
// =============================================================================
// #include <android/binder_manager.h>
// #include <android/binder_process.h>
// ABinderProcess_setThreadPoolMaxThreadCount(4);
// ABinderProcess_startThreadPool();
// std::shared_ptr<MyHal> hal = ndk::SharedRefBase::make<MyHal>();
// const std::string inst = std::string(IHal::descriptor) + "/default";
// AServiceManager_addService(hal->asBinder().get(), inst.c_str());
// ABinderProcess_joinThreadPool();
//
// =============================================================================
// 错误处理与 SELinux：返回码与 AIDL 约定一致；PLOG 带 errno；oneway 不抛异常到驱动。
// 为 hal、设备节点、sysfs 配置独立 sepolicy type。
// =============================================================================
