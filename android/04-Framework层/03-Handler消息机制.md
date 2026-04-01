# Handler 与消息机制

Android 主线程与绝大多数后台协作都建立在 **Handler**、**Looper**、**MessageQueue** 之上。Choreographer 帧回调、输入分发、Binder 回调往 UI 的投递，最终都落回这条消息链。本文从 API 语义、完整处理路径、主线程特殊性、HandlerThread、IdleHandler、同步屏障、空闲判断与 ANR 关联等方面展开，便于读者把“卡顿”问题映射到队列与线程模型上排查。历史上 **AsyncTask** 也曾依赖 **InternalHandler** 切换线程，现已被 **Executor** 与 **协程** 取代，但底层“回到主线程消息队列”的思想未变；阅读遗留代码时仍会遇见相关痕迹。

## 一、Handler / Looper / MessageQueue 的角色分工

**Handler** 持有对 **MessageQueue** 的引用（通常来自关联的 **Looper**），对外提供 **sendMessage**、**sendMessageDelayed**、**post**、**postAtFrontOfQueue** 等 API。**Looper** 在指定线程上调用 **loop()**，不断从队列 **next()** 取出 **Message**，再调用 **msg.target.dispatchMessage(msg)**。**MessageQueue** 维护按触发时间排序的链表，并与 Native 层 **MessageQueue** 协作，通过 **epoll** 等待下次超时或立即唤醒。

三者关系可简记为：**Handler 生产消息，MessageQueue 存储与排序，Looper 消费并回调**。同一线程共享一个 Looper，多个 Handler 可挂到同一 Looper 上，从而在同一消息泵上复用顺序语义。消息 **what** 字段常用于区分业务分支，配合 **obtain** 复用可减少 GC 压力；**arg1/arg2** 适合轻量整型传参，对象载荷尽量短生命周期，避免隐式持有大对象。

## 二、消息处理流程：sendMessage → enqueueMessage → next → dispatchMessage

**sendMessage** 最终走到 **enqueueMessage**，根据 **msg.when**（基于 **SystemClock.uptimeMillis()**）插入合适位置，必要时 **nativeWake** 唤醒阻塞中的 **next()**。**Looper.loop** 中若 **queue.next()** 返回非空消息，则进入分发；若带 **Runnable callback**，优先执行 **callback.run()**；否则进入 **Handler.handleMessage**。处理结束后 **recycleUnchecked** 回收 **Message** 对象到池中以降低分配。若误用 **Message.obtain** 后长期持有引用，可能造成池饥饿或逻辑错乱。异常若从 **handleMessage** 抛出且未被捕获，可能导致 **Looper** 终止循环，进程随后陷入不可用状态，生产代码必须在边界捕获或上报，并记录上下文以便回溯。

**postAtFrontOfQueue** 可将 Runnable 插到队头，但会破坏严格时间顺序，仅应急使用。**sendMessageAtTime** 与 **postDelayed** 是定时任务的基础，与 **BadTokenException** 等窗口问题联调时要注意 Activity 销毁后取消回调。轮询若用 **while+sleep** 在子线程野蛮实现，既难与生命周期对齐，也无法享受系统统一的省电与冻结策略，应改为 **Handler** 定时消息或 **AlarmManager/WorkManager** 视场景选择。

## 三、主线程 Looper：ActivityThread.main → prepareMainLooper

应用入口 **ActivityThread.main** 调用 **Looper.prepareMainLooper()** 与 **Looper.loop()**。此后 **Activity** 生命周期、**View** 绘制调度、**Choreographer**、部分 **Input** 回调，都通过主线程 Handler 投递。**runOnUiThread**、**View.post** 本质也是向主队列塞任务。子线程直接触碰 **View** 会触发 **CalledFromWrongThreadException**。主线程 Looper 可通过 **Looper.getMainLooper()** 取得，构造 **Handler(Looper.getMainLooper())** 可在任意线程向 UI 投递。

## 四、HandlerThread

**HandlerThread** 继承 **Thread**，内部 **Looper.prepare** + **loop**，对外 **getLooper()** 阻塞直到就绪。适合需要**串行**后台队列的场景：数据库写入、顺序网络回调聚合等。退出时 **quitSafely()** 处理已有消息后结束循环，避免粗暴 **interrupt** 导致状态不一致。与 **Executor** 线程池相比，HandlerThread 提供明确的消息顺序与延迟 API，但吞吐受单线程限制。若在同一 HandlerThread 上混合 CPU 重任务与轻量 UI 前置逻辑，会形成隐性排队，表现为“操作明明在后台线程却仍慢”，需要拆队列或限流。

## 五、IdleHandler

**MessageQueue.addIdleHandler** 注册的回调在队列“空闲”（暂无可立即处理的消息）时触发，返回 **true** 保留、**false** 移除。可用于低优先级预热、懒加载统计。注意：空闲并不等于 CPU 空闲，若 **queueIdle** 内耗时过长，会推迟后续消息，引发隐性卡顿。不要在 IdleHandler 里再同步等待主线程，以免死锁。

## 六、同步屏障（Sync Barrier）与异步消息

**postSyncBarrier** 向队列插入屏障，使标记为 **异步** 的消息（**setAsynchronous(true)**）优先于普通同步消息被处理。Framework 内部用于 **Choreographer** 与渲染管线协调，确保 **vsync** 相关消息优先。屏障必须 **removeSyncBarrier** 配对，否则普通消息可能长期得不到执行。应用层不应依赖隐藏 API 随意插入屏障，否则极易造成难以复现的饥饿问题。

**Barrier 与帧率**：在极端掉帧场景下，若异步消息过多，也可能挤压普通消息，表现为点击迟滞但动画仍在推进——此类问题需用 **systrace** 观察 **Choreographer** 与 **Traversal** 是否被推迟，而不是仅凭 FPS 计数下结论。

## 七、MessageQueue.isIdle 与监控意义

**isIdle** 表示当前是否没有立即可投递的消息（实现随版本微调）。可用于采样性能埋点：在相对空闲时做轻量任务。与 **IdleHandler** 相比，**isIdle** 更偏主动轮询式判断，使用频率应克制，避免在热路径上反复调用带来锁竞争。

## 八、ANR 与 Handler 的关系

**ANR** 常见根因是主线程在 **dispatchMessage** 中执行过久：重度 **onDraw**、同步 **Binder**、锁等待、大量 **JSON** 解析等。输入 **ANR** 往往伴随输入事件未及时分发；广播 **ANR** 与 **onReceive** 主线程超时相关。定位手段：**StrictMode**、**Systrace/Perfetto** 看主线程切片、**Looper.setMessageLogging** 打印 **>>>>> Dispatch** 与 **<<<<< Finished** 间隔、**MainThreadMonitor** 自建采样。修复思路：**耗时逻辑移出主线程**、缩小持锁范围、拆分长消息、使用 **协程/线程池** 并仅在结果回主线程刷新 UI。

**Choreographer** **doFrame** 超时也会造成掉帧体感，与消息机制共享主线程时间片，应一并纳入性能预算。

**Service 与 Broadcast** 若默认在主线程回调，同样受消息队列约束：**onStartCommand** 里同步写盘或网络，会阻塞后续启动请求；有序广播链路过长会放大延迟。将重活交给 **IntentService**（已废弃场景用 **JobIntentService** 或 **WorkManager**）本质是另起工作线程，避免霸占主 Looper。

## 九、常见误区与最佳实践

勿在 **Handler.handleMessage** 内再 **sleep** 等待网络；勿默认 **new Handler()** 在子线程会成功（需先 **Looper.prepare**）；内存泄漏场景：**非静态内部类 Handler** 持有 **Activity** 引用，配合 **postDelayed** 长延迟时，应在 **onDestroy** **removeCallbacksAndMessages(null)**。对于 **ViewModel** + **LiveData** 架构，仍要理解底层何时切回主线程，以免在错误线程 **setValue**。**RxJava** **observeOn(AndroidSchedulers.mainThread())** 亦基于 **Handler**；切线程失败时常表现为 **IllegalStateException** 或静默不刷新，需要核对 **Scheduler** 与 **dispose** 时机。

## 十、Native 层 MessageQueue 与唤醒

Java **MessageQueue** 依赖 **nativePollOnce** 进入阻塞，直到超时、新消息到达或文件描述符事件（如 **Binder**）唤醒。理解这一点可解释“为何子线程 **Handler** 在 **queue.next** 上会阻塞而不耗 CPU”。**quit** 时 native 层会唤醒并清理，避免僵尸线程。**Slow delivery** 日志有时与 Native 唤醒延迟或系统负载相关，需要结合 **kernel** **sched** 信息判断。

## 十一、与 Executor、协程的对比

**ExecutorService** 提供并行线程池，适合 CPU 密集型并行任务；**Handler** 强调同线程顺序与定时语义。Kotlin **协程** 通过 **Dispatcher.Main** 仍落回主 **Handler**。选型原则：**需要严格顺序与延迟 API** 用 HandlerThread；**需要高并发短任务** 用线程池；**结构化并发与取消** 用协程，并在 **onDestroy** **cancel**。

## 十二、调试清单（简）

主线程卡顿时依次检查：**最近业务日志** → **是否持有全局锁** → **Trace 主线程栈** → **Binder 阻塞** → **GC/锁竞争** → **消息日志**。对疑难问题可临时注入 **Printer** 记录每条 **Message.what** 与耗时，注意发布环境务必移除以免性能回退与隐私风险。对自动化测试而言，可在 **IdlingResource** 中等待主线程空闲，其实现同样依赖 **Looper** 与 **queue** 状态探测，与本文概念一致。

## 十三、小结

**enqueueMessage → next → dispatchMessage** 是 Android 线程模型的主轴。掌握主线程 Looper、HandlerThread、IdleHandler、同步屏障与 ANR 的因果链，能把“卡一下”的感性描述转化为可度量的消息延迟与可验证的修复方案；与 Binder、渲染、输入系统对照阅读，可进一步理解系统为何坚持“单 UI 线程 + 消息泵”的设计哲学。建议读者在示例工程中构造 **postDelayed** 泄漏与 **主线程 sleep** 两种反例，用 **Android Studio Profiler** 与 **Perfetto** 各抓一份 trace，对照本文路径在时间线上标注 **dispatch** 区间，以形成可迁移的排查习惯。

延伸：**系统进程** 中同样大量使用 **Handler**，如 **ActivityManagerService** 的 **MainHandler**、**WindowManager** 内部 **H** 处理器；分析 **system_server** 卡顿时，除应用主线程外也要关注这些 **FgThread**/**UiThread** 变体。应用层虽不可直接操作，但理解其存在有助于阅读 **ANR trace** 中混杂的系统栈帧。至此，Handler 机制从 API 到系统侧落点已覆盖完整，可与 Binder、图形栈文档交叉阅读以构建端到端延迟模型。
