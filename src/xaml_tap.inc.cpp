// ============================================================================
// Generic XAML attach (TAP) for one XAML framework
//
// Windows uses two XAML stacks in explorer.exe: File Explorer's header is
// WinUI 3 (Microsoft.UI.Xaml), the taskbar is system XAML (Windows.UI.Xaml).
// XamlHook<Traits> attaches to one of them through XAML diagnostics, reports
// every element added on an enabled thread to Traits::ApplyRules, and hands
// unstyled elements back to the diagnostics so they can be freed.
//
// The approach follows the Windows 11 File Explorer/Taskbar Styler mods by
// m417z (GPL-3.0).
//
// Traits provides:
//   CLSID kClsid; const wchar_t* kConnectionPrefix;
//   HMODULE DiagnosticsModule();
//   bool ApplyRules(winrt::Windows::Foundation::IInspectable const&);
//   void RestoreAllForCurrentThread();
//   using DispatcherQueue = ...;  // matching the framework
// ============================================================================

namespace xaml {

namespace wf = winrt::Windows::Foundation;

// XamlDiagnostics implements this too; xamlom.h doesn't declare it.
// UnregisterInstance drops the reference the diagnostics keep per element.
constexpr GUID IID_IXamlDiagnosticsTestHooks = {
    0x735941a2, 0x3ee3, 0x495a, {0x8d, 0xa9, 0x97, 0x26, 0x27, 0x00, 0x30, 0x75}};
struct IXamlDiagnosticsTestHooks : IUnknown {
    virtual HRESULT STDMETHODCALLTYPE UnregisterInstance(InstanceHandle handle) = 0;
    virtual HRESULT STDMETHODCALLTYPE TryGetDispatcherQueueForObject(InstanceHandle, void**) = 0;
};

// Runs proc synchronously on the window's thread.
void RunOnWindowThread(HWND hwnd, void (*proc)()) {
    static const UINT msg = RegisterWindowMessage(L"Windhawk_RunOnWindowThread_" WH_MOD_ID);
    DWORD tid = GetWindowThreadProcessId(hwnd, nullptr);
    if (!tid) {
        return;
    }
    if (tid == GetCurrentThreadId()) {
        proc();
        return;
    }
    HHOOK hook = SetWindowsHookEx(
        WH_CALLWNDPROC,
        [](int code, WPARAM wp, LPARAM lp) -> LRESULT {
            auto cwp = (const CWPSTRUCT*)lp;
            if (code == HC_ACTION && cwp->message == msg) {
                ((void (*)())cwp->lParam)();
            }
            return CallNextHookEx(nullptr, code, wp, lp);
        },
        nullptr, tid);
    if (hook) {
        SendMessage(hwnd, msg, 0, (LPARAM)proc);
        UnhookWindowsHookEx(hook);
    }
}

template <class Traits>
class VisualTreeWatcher;

template <class Traits>
struct XamlHook {
    using Watcher = VisualTreeWatcher<Traits>;
    using Timer = decltype(std::declval<typename Traits::DispatcherQueue>().CreateTimer());

    static inline thread_local bool threadEnabled;
    static inline thread_local std::unordered_set<InstanceHandle> styledHandles;
    static inline thread_local std::vector<InstanceHandle> pendingRelease;
    static inline thread_local Timer releaseTimer{nullptr};
    static inline thread_local typename Timer::Tick_revoker releaseTimerRevoker;

    [[clang::no_destroy]] static inline winrt::com_ptr<Watcher> watcher;
    static inline SRWLOCK watcherLock = SRWLOCK_INIT;
    static inline std::atomic<bool> tapInjected;
    static inline std::atomic<bool> stopping;  // set by Detach(); no new work after it
    static inline PTP_TIMER retryTimer;
    static inline std::atomic<int> retriesLeft;

    // Every thread that was ever enabled, so uninit reaches it even after the
    // window that enabled it has closed.
    struct EnabledThread {
        DWORD id;
        HANDLE handle;  // SYNCHRONIZE, to notice the thread exiting
        typename Traits::DispatcherQueue queue{nullptr};
    };
    // The elements hold DispatcherQueue references that mustn't be released at
    // process exit; TeardownAllThreads releases them explicitly with reset().
    [[clang::no_destroy]] static inline std::optional<std::vector<EnabledThread>> enabledThreads{std::in_place};
    static inline SRWLOCK enabledThreadsLock = SRWLOCK_INIT;

    static typename Traits::DispatcherQueue CurrentQueue() {
        try {
            return Traits::DispatcherQueue::GetForCurrentThread();
        } catch (...) {
            return nullptr;
        }
    }

    // The queue may not exist yet when a thread is enabled (the desktop thread
    // gets WinUI 3 content only with its first context menu). Teardown falls
    // back to the thread's windows if it never appears.
    static void RegisterCurrentThread() {
        EnabledThread entry{GetCurrentThreadId(), OpenThread(SYNCHRONIZE, FALSE, GetCurrentThreadId()),
                            CurrentQueue()};
        AcquireSRWLockExclusive(&enabledThreadsLock);
        if (!enabledThreads) {  // torn down
            ReleaseSRWLockExclusive(&enabledThreadsLock);
            if (entry.handle) {
                CloseHandle(entry.handle);
            }
            return;
        }
        // Forget threads that have exited (each File Explorer window has one).
        std::erase_if(*enabledThreads, [](EnabledThread& t) {
            if (!t.handle || WaitForSingleObject(t.handle, 0) != WAIT_OBJECT_0) {
                return false;
            }
            CloseHandle(t.handle);
            return true;
        });
        enabledThreads->push_back(std::move(entry));
        ReleaseSRWLockExclusive(&enabledThreadsLock);
    }

    // Called on enabled threads as reports arrive, to pick up a queue that
    // didn't exist when the thread was registered.
    static inline thread_local bool threadQueueKnown;
    static void UpdateCurrentThreadQueue() {
        if (threadQueueKnown) {
            return;
        }
        auto queue = CurrentQueue();
        if (!queue) {
            return;
        }
        threadQueueKnown = true;
        DWORD id = GetCurrentThreadId();
        AcquireSRWLockExclusive(&enabledThreadsLock);
        if (enabledThreads) {
            for (auto& t : *enabledThreads) {
                if (t.id == id && !t.queue) {
                    t.queue = queue;
                }
            }
        }
        ReleaseSRWLockExclusive(&enabledThreadsLock);
    }

    // Fallback teardown for a thread without a queue: through one of its
    // windows, if it still has any.
    static void TeardownThroughWindow(DWORD threadId) {
        HWND hwnd = nullptr;
        EnumThreadWindows(
            threadId,
            [](HWND w, LPARAM lp) -> BOOL {
                *reinterpret_cast<HWND*>(lp) = w;
                return FALSE;
            },
            reinterpret_cast<LPARAM>(&hwnd));
        if (hwnd) {
            RunOnWindowThread(hwnd, [] {
                if (threadEnabled) {
                    TeardownCurrentThread();
                }
            });
        }
    }

    static winrt::com_ptr<Watcher> GetWatcher() {
        AcquireSRWLockShared(&watcherLock);
        auto w = watcher;
        ReleaseSRWLockShared(&watcherLock);
        return w;
    }

    static winrt::com_ptr<Watcher> ExchangeWatcher(winrt::com_ptr<Watcher> w) {
        AcquireSRWLockExclusive(&watcherLock);
        std::swap(watcher, w);
        ReleaseSRWLockExclusive(&watcherLock);
        return w;
    }

    // Unstyled elements are handed back once a burst of reports has settled.
    // Releasing from inside a report would re-enter XAML mid-walk, hence the
    // dispatcher timer.
    static void DrainReleases();

    static void QueueRelease(InstanceHandle h) {
        if (!h) {
            return;
        }
        pendingRelease.push_back(h);
        try {
            if (!releaseTimer) {
                auto queue = Traits::DispatcherQueue::GetForCurrentThread();
                if (!queue) {
                    return;
                }
                releaseTimer = queue.CreateTimer();
                releaseTimer.IsRepeating(false);
                releaseTimer.Interval(std::chrono::milliseconds{200});
                releaseTimerRevoker = releaseTimer.Tick(winrt::auto_revoke,
                                                        [](auto&&, auto&&) { DrainReleases(); });
            }
            releaseTimer.Start();  // restarts: drains 200 ms after the last report
        } catch (...) {
        }
    }

    static HRESULT InjectTAP() {
        HMODULE self = GetCurrentModuleHandle();
        WCHAR location[MAX_PATH];
        if (!self || !GetModuleFileName(self, location, ARRAYSIZE(location))) {
            return E_FAIL;
        }
        HMODULE diag = Traits::DiagnosticsModule();
        if (!diag) {
            return HRESULT_FROM_WIN32(ERROR_MOD_NOT_FOUND);
        }
        auto ixde = reinterpret_cast<decltype(&InitializeXamlDiagnosticsEx)>(
            GetProcAddress(diag, "InitializeXamlDiagnosticsEx"));
        if (!ixde) {
            return HRESULT_FROM_WIN32(ERROR_PROC_NOT_FOUND);
        }
        // The connection name is numbered; try until one is found.
        HRESULT hr = E_FAIL;
        for (int i = 1; i <= 10000; ++i) {
            WCHAR conn[64];
            wsprintf(conn, L"%s%d", Traits::kConnectionPrefix, i);
            hr = ixde(conn, GetCurrentProcessId(), L"", location, Traits::kClsid, nullptr);
            if (hr != HRESULT_FROM_WIN32(ERROR_NOT_FOUND)) {
                Wh_Log(L"InjectTAP %s%d -> %08X", Traits::kConnectionPrefix, i, hr);
                break;
            }
        }
        return hr;
    }

    static void ScheduleRetry() {
        if (stopping) {
            return;
        }
        if (!retryTimer) {
            retriesLeft = 20;
            retryTimer = CreateThreadpoolTimer(
                [](PTP_CALLBACK_INSTANCE, PVOID, PTP_TIMER) {
                    if (stopping || tapInjected || --retriesLeft < 0) {
                        return;
                    }
                    tapInjected = true;
                    if (FAILED(InjectTAP())) {
                        tapInjected = false;
                        ScheduleRetry();
                    }
                },
                nullptr, nullptr);
        }
        if (retryTimer) {
            FILETIME due = {};
            *(LONGLONG*)&due = -500 * 10000LL;  // 500 ms
            SetThreadpoolTimer(retryTimer, &due, 0, 0);
        }
    }

    // Enables the current thread and makes sure the TAP is attached.
    static void EnableCurrentThread() {
        if (stopping) {
            return;
        }
        if (!threadEnabled) {
            threadEnabled = true;
            threadQueueKnown = false;
            RegisterCurrentThread();
        }
        // Even on an enabled thread: a new window there may come after the
        // retries have run out.
        if (tapInjected.exchange(true)) {
            return;
        }
        HRESULT hr = InjectTAP();
        if (FAILED(hr)) {
            // The XAML framework may load a moment after the window appears.
            Wh_Log(L"InjectTAP failed: %08X, will retry", hr);
            tapInjected = false;
            ScheduleRetry();
        }
    }

    // Runs on each enabled UI thread during uninit.
    static void TeardownCurrentThread() {
        Traits::RestoreAllForCurrentThread();
        if (auto w = GetWatcher()) {
            for (InstanceHandle h : styledHandles) {
                w->ReleaseHandle(h);
            }
        }
        styledHandles.clear();
        if (releaseTimer) {
            try {
                releaseTimer.Stop();
            } catch (...) {
            }
        }
        releaseTimerRevoker.revoke();
        releaseTimer = nullptr;
        DrainReleases();
        threadEnabled = false;
    }

    // Runs TeardownCurrentThread on every enabled thread that still exists,
    // through its dispatcher queue, and waits for each one.
    static void TeardownAllThreads() {
        AcquireSRWLockExclusive(&enabledThreadsLock);
        std::vector<EnabledThread> threads;
        if (enabledThreads) {
            threads = std::move(*enabledThreads);
            enabledThreads.reset();
        }
        ReleaseSRWLockExclusive(&enabledThreadsLock);

        for (auto& thread : threads) {
            if (thread.id == GetCurrentThreadId()) {
                TeardownCurrentThread();
            } else if (!thread.queue) {
                TeardownThroughWindow(thread.id);
            } else if (thread.handle) {
                HANDLE done = CreateEvent(nullptr, TRUE, FALSE, nullptr);
                bool queued = false;
                try {
                    queued = done && thread.queue.TryEnqueue([done] {
                        if (threadEnabled) {
                            TeardownCurrentThread();
                        }
                        SetEvent(done);
                    });
                } catch (...) {
                }
                if (queued) {
                    // Either the teardown ran, or the thread (and with it
                    // everything it held) is gone.
                    HANDLE waits[] = {done, thread.handle};
                    WaitForMultipleObjects(2, waits, FALSE, INFINITE);
                } else {
                    TeardownThroughWindow(thread.id);
                }
                if (done) {
                    CloseHandle(done);
                }
            }
            if (thread.handle) {
                CloseHandle(thread.handle);
            }
        }
    }

    // Call after TeardownAllThreads.
    static void Detach() {
        stopping = true;
        if (retryTimer) {
            SetThreadpoolTimer(retryTimer, nullptr, 0, 0);
            WaitForThreadpoolTimerCallbacks(retryTimer, TRUE);
            CloseThreadpoolTimer(retryTimer);
            retryTimer = nullptr;
        }
        if (auto w = ExchangeWatcher(nullptr)) {
            w->WaitForAdviseThread();
            w->Unadvise();
        }
    }
};

template <class Traits>
class VisualTreeWatcher
    : public winrt::implements<VisualTreeWatcher<Traits>, IVisualTreeServiceCallback2, winrt::non_agile> {
    using Hook = XamlHook<Traits>;

   public:
    explicit VisualTreeWatcher(winrt::com_ptr<IUnknown> site) : m_diag(site.as<IXamlDiagnostics>()) {
        m_diag->QueryInterface(IID_IXamlDiagnosticsTestHooks, m_testHooks.put_void());
        // AdviseVisualTreeChange can hang when called from this thread. The
        // handle is kept so that Detach() can wait for the call to return.
        this->AddRef();
        m_adviseThread = CreateThread(
            nullptr, 0,
            [](LPVOID p) -> DWORD {
                auto self = reinterpret_cast<VisualTreeWatcher*>(p);
                HRESULT hr = self->m_diag.template as<IVisualTreeService3>()->AdviseVisualTreeChange(self);
                if (FAILED(hr)) {
                    Wh_Log(L"AdviseVisualTreeChange failed: %08X", hr);
                }
                self->Release();
                return 0;
            },
            this, 0, nullptr);
        if (!m_adviseThread) {
            this->Release();
        }
    }

    ~VisualTreeWatcher() {
        if (m_adviseThread) {
            CloseHandle(m_adviseThread);
        }
    }

    void WaitForAdviseThread() {
        if (m_adviseThread) {
            WaitForSingleObject(m_adviseThread, INFINITE);
        }
    }

    void Unadvise() { m_diag.template as<IVisualTreeService3>()->UnadviseVisualTreeChange(this); }

    void ReleaseHandle(InstanceHandle handle) {
        if (m_testHooks) {
            m_testHooks->UnregisterInstance(handle);
        }
    }

   private:
    HRESULT STDMETHODCALLTYPE OnVisualTreeChange(ParentChildRelation relation,
                                                 VisualElement element,
                                                 VisualMutationType mutation) override try {
        if (!Hook::threadEnabled) {
            return S_OK;
        }
        Hook::UpdateCurrentThreadQueue();
        if (mutation == Add) {
            try {
                wf::IInspectable obj;
                if (SUCCEEDED(m_diag->GetIInspectableFromHandle(
                        element.Handle, reinterpret_cast<::IInspectable**>(winrt::put_abi(obj)))) &&
                    obj && Traits::ApplyRules(obj)) {
                    Hook::styledHandles.insert(element.Handle);
                }
            } catch (...) {
            }
            Hook::QueueRelease(element.Handle);
            Hook::QueueRelease(relation.Parent);
        } else if (mutation == Remove) {
            Hook::styledHandles.erase(element.Handle);
            Hook::QueueRelease(element.Handle);
        }
        return S_OK;
    } catch (...) {
        return S_OK;  // an error return stops further reports
    }

    HRESULT STDMETHODCALLTYPE OnElementStateChanged(InstanceHandle, VisualElementState, LPCWSTR) noexcept override {
        return S_OK;
    }

    winrt::com_ptr<IXamlDiagnostics> m_diag;
    winrt::com_ptr<IXamlDiagnosticsTestHooks> m_testHooks;
    HANDLE m_adviseThread = nullptr;
};

template <class Traits>
void XamlHook<Traits>::DrainReleases() {
    auto pending = std::move(pendingRelease);
    pendingRelease.clear();
    auto w = GetWatcher();
    if (!w) {
        return;
    }
    std::sort(pending.begin(), pending.end());
    pending.erase(std::unique(pending.begin(), pending.end()), pending.end());
    for (InstanceHandle h : pending) {
        if (!styledHandles.contains(h)) {
            w->ReleaseHandle(h);
        }
    }
}

template <class Traits>
class TAP : public winrt::implements<TAP<Traits>, IObjectWithSite, winrt::non_agile> {
    using Hook = XamlHook<Traits>;

   public:
    HRESULT STDMETHODCALLTYPE SetSite(IUnknown* site) override try {
        if (auto previous = Hook::ExchangeWatcher(nullptr)) {
            previous->Unadvise();
        }
        m_site.copy_from(site);
        if (m_site) {
            // Undo the reference InitializeXamlDiagnosticsEx took on our DLL.
            FreeLibrary(GetCurrentModuleHandle());
            Hook::ExchangeWatcher(winrt::make_self<VisualTreeWatcher<Traits>>(m_site));
        }
        return S_OK;
    } catch (...) {
        return winrt::to_hresult();
    }

    HRESULT STDMETHODCALLTYPE GetSite(REFIID riid, void** ppv) noexcept override {
        return m_site.as(riid, ppv);
    }

   private:
    winrt::com_ptr<IUnknown> m_site;
};

template <class T>
struct SimpleFactory : winrt::implements<SimpleFactory<T>, IClassFactory, winrt::non_agile> {
    HRESULT STDMETHODCALLTYPE CreateInstance(IUnknown* outer, REFIID riid, void** ppv) override try {
        *ppv = nullptr;
        if (outer) {
            return CLASS_E_NOAGGREGATION;
        }
        return winrt::make<T>().as(riid, ppv);
    } catch (...) {
        return winrt::to_hresult();
    }
    HRESULT STDMETHODCALLTYPE LockServer(BOOL) noexcept override { return S_OK; }
};

// ---------------------------------------------------------------- property tracking

// Remembers each property's original local value so uninit can put it back.
// Values are "sticky": if the app's own code changes the property later (the
// taskbar re-shows its top line, for example), the value is set again.
template <class DependencyObject, class DependencyProperty>
struct AppliedValues {
    struct Entry {
        winrt::weak_ref<DependencyObject> element;
        DependencyProperty property{nullptr};
        wf::IInspectable original;  // local value before we changed it
        wf::IInspectable value;     // value we want
        int64_t token = 0;          // property-changed callback
    };
    std::vector<Entry> entries;
    bool reapplying = false;

    Entry* Find(DependencyObject const& d, DependencyProperty const& dp) {
        for (auto& e : entries) {
            if (e.property == dp) {
                if (auto el = e.element.get(); el && el == d) {
                    return &e;
                }
            }
        }
        return nullptr;
    }

    void Set(DependencyObject const& d, DependencyProperty const& dp, wf::IInspectable const& value) {
        Entry* entry = Find(d, dp);
        if (!entry) {
            // Elements that were destroyed can't call back; forget them.
            std::erase_if(entries, [](Entry const& e) { return !e.element.get(); });
            entries.push_back({winrt::make_weak(d), dp, d.ReadLocalValue(dp), value, 0});
            entry = &entries.back();
            entry->token = d.RegisterPropertyChangedCallback(
                dp, [this](DependencyObject const& sender, DependencyProperty const& prop) {
                    if (reapplying) {
                        return;
                    }
                    if (Entry* e = Find(sender, prop); e && sender.ReadLocalValue(prop) != e->value) {
                        reapplying = true;
                        try {
                            sender.SetValue(prop, e->value);
                        } catch (...) {
                        }
                        reapplying = false;
                    }
                });
        } else {
            entry->value = value;
        }
        reapplying = true;
        try {
            d.SetValue(dp, value);
        } catch (...) {
        }
        reapplying = false;
    }

    template <class UnsetValueFn>
    void RestoreAll(UnsetValueFn unsetValue) {
        reapplying = true;
        for (auto it = entries.rbegin(); it != entries.rend(); ++it) {
            try {
                if (auto el = it->element.get()) {
                    if (it->token) {
                        el.UnregisterPropertyChangedCallback(it->property, it->token);
                    }
                    if (it->original == unsetValue()) {
                        el.ClearValue(it->property);
                    } else {
                        el.SetValue(it->property, it->original);
                    }
                }
            } catch (...) {
            }
        }
        entries.clear();
        reapplying = false;
    }
};
// ---------------------------------------------------------------- window helpers

template <class Pred>
std::vector<HWND> ProcessWindows(Pred pred) {
    struct Param {
        Pred* pred;
        std::vector<HWND> result;
    } param{&pred, {}};
    EnumWindows(
        [](HWND hwnd, LPARAM lp) -> BOOL {
            auto& p = *reinterpret_cast<Param*>(lp);
            DWORD pid = 0;
            GetWindowThreadProcessId(hwnd, &pid);
            if (pid == GetCurrentProcessId() && (*p.pred)(hwnd)) {
                p.result.push_back(hwnd);
            }
            return TRUE;
        },
        (LPARAM)&param);
    return param.result;
}

bool ClassIs(HWND hwnd, const wchar_t* cls) {
    WCHAR buf[128];
    return hwnd && GetClassName(hwnd, buf, ARRAYSIZE(buf)) && _wcsicmp(buf, cls) == 0;
}

bool EndsWith(std::wstring_view s, std::wstring_view suffix) {
    return s.size() >= suffix.size() && s.substr(s.size() - suffix.size()) == suffix;
}

}  // namespace xaml

