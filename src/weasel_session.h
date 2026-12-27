#pragma once
#include <QString>
#include <windows.h>
#include <msctf.h>
#include <wrl/client.h>

// Declare before the engine. Restore the original server only after librime
// has released its user database, including on early returns during startup.
class WeaselSession final {
public:
    WeaselSession() = default;
    WeaselSession(const WeaselSession&) = delete;
    WeaselSession& operator=(const WeaselSession&) = delete;
    ~WeaselSession();

    bool suspendOfficial();
    bool activate();

private:
    QString restartPath;
    Microsoft::WRL::ComPtr<ITfInputProcessorProfileMgr> profiles;
    TF_INPUTPROCESSORPROFILE previous{};
    bool enabledHere = false;
    bool switched = false;
};
