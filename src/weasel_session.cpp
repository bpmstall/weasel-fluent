#include "weasel_session.h"
#include "rime_paths.h"
#include "../tsf/globals.h"

#include <QDebug>
#include <QDir>
#include <QFileInfo>
#include <QProcess>
#include <tlhelp32.h>

namespace {
struct Handle {
    HANDLE value;
    ~Handle() { if (value && value != INVALID_HANDLE_VALUE) CloseHandle(value); }
};

bool isFluent(const TF_INPUTPROCESSORPROFILE& profile) {
    return profile.dwProfileType == TF_PROFILETYPE_INPUTPROCESSOR &&
        profile.clsid == CLSID_WeaselFluentTextService &&
        profile.guidProfile == GUID_WeaselFluentProfile;
}

bool checked(const char* operation, HRESULT hr) {
    if (hr == S_OK) return true;
    qCritical() << operation << "failed, HRESULT" << Qt::hex << quint32(hr);
    return false;
}
}

bool WeaselSession::suspendOfficial() {
    DWORD session;
    if (!ProcessIdToSessionId(GetCurrentProcessId(), &session)) return false;
    Handle snapshot{CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0)};
    PROCESSENTRY32W entry{sizeof(entry)};
    if (!Process32FirstW(snapshot.value, &entry)) return false;
    DWORD pid = 0;
    do {
        if (_wcsicmp(entry.szExeFile, L"WeaselServer.exe") != 0) continue;
        DWORD other;
        if (!ProcessIdToSessionId(entry.th32ProcessID, &other)) return false;
        if (other != session) continue;
        if (pid) {
            qCritical() << "Several Weasel servers in this session. Quit them manually.";
            return false;
        }
        pid = entry.th32ProcessID;
    } while (Process32NextW(snapshot.value, &entry));
    if (GetLastError() != ERROR_NO_MORE_FILES) return false;
    if (!pid) return true;

    Handle process{OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION | SYNCHRONIZE, FALSE, pid)};
    wchar_t path[32768];
    DWORD size = DWORD(std::size(path));
    const auto root = RimePaths::weaselRoot();
    if (!process.value || !QueryFullProcessImageNameW(process.value, 0, path, &size) ||
        root.isEmpty() || QFileInfo(QString::fromWCharArray(path, size)) !=
                          QFileInfo(root + "/WeaselServer.exe")) {
        qCritical() << "Cannot verify the running WeaselServer. Quit it manually.";
        return false;
    }

    QProcess quit;
    quit.setWorkingDirectory(root);
    quit.start(root + "/WeaselServer.exe", {"/q"});
    if (!quit.waitForStarted(5000)) return false;
    if (WaitForSingleObject(process.value, 10000) != WAIT_OBJECT_0) {
        qCritical() << "Official server did not quit. Fluent will not open its user database.";
        return false;
    }
    restartPath = root + "/WeaselServer.exe";
    return quit.waitForFinished(3000) || quit.state() == QProcess::NotRunning;
}

bool WeaselSession::activate() {
    // QApplication already owns the STA. Switch only this desktop, not the
    // user's default input method or the system language list.
    if (!checked("TSF manager", CoCreateInstance(CLSID_TF_InputProcessorProfiles, nullptr,
            CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&profiles)))) return false;
    TF_INPUTPROCESSORPROFILE fluent{};
    if (!checked("Read Fluent profile", profiles->GetProfile(TF_PROFILETYPE_INPUTPROCESSOR,
            TEXTSERVICE_LANGID, CLSID_WeaselFluentTextService, GUID_WeaselFluentProfile,
            nullptr, &fluent))) return false;
    if (!checked("Read active keyboard", profiles->GetActiveProfile(GUID_TFCAT_TIP_KEYBOARD,
                                                                   &previous))) return false;
    const DWORD flags = TF_IPPMF_FORSESSION | TF_IPPMF_DONTCARECURRENTINPUTLANGUAGE;
    enabledHere = !(fluent.dwFlags & TF_IPP_FLAG_ENABLED);
    if (!checked("Activate Fluent", profiles->ActivateProfile(TF_PROFILETYPE_INPUTPROCESSOR,
            TEXTSERVICE_LANGID, CLSID_WeaselFluentTextService, GUID_WeaselFluentProfile,
            nullptr, flags | TF_IPPMF_ENABLEPROFILE))) return false;
    switched = !isFluent(previous);
    TF_INPUTPROCESSORPROFILE active{};
    return checked("Verify active keyboard", profiles->GetActiveProfile(GUID_TFCAT_TIP_KEYBOARD,
                   &active)) && isFluent(active);
}

WeaselSession::~WeaselSession() {
    if (!restartPath.isEmpty() &&
        !QProcess::startDetached(restartPath, {}, QFileInfo(restartPath).absolutePath()))
        qCritical() << "Restart WeaselServer manually:" << restartPath;
    if (!profiles) return;
    TF_INPUTPROCESSORPROFILE current{};
    if (switched && profiles->GetActiveProfile(GUID_TFCAT_TIP_KEYBOARD, &current) == S_OK &&
        isFluent(current)) {
        const bool layout = previous.dwProfileType == TF_PROFILETYPE_KEYBOARDLAYOUT;
        checked("Restore keyboard", profiles->ActivateProfile(previous.dwProfileType,
            previous.langid, layout ? CLSID_NULL : previous.clsid,
            layout ? GUID_NULL : previous.guidProfile, layout ? previous.hkl : nullptr,
            TF_IPPMF_FORSESSION | TF_IPPMF_DONTCARECURRENTINPUTLANGUAGE));
    }
    if (enabledHere) {
        Microsoft::WRL::ComPtr<ITfInputProcessorProfiles> legacy;
        if (checked("TSF profiles", profiles.As(&legacy)))
            checked("Disable Fluent", legacy->EnableLanguageProfile(CLSID_WeaselFluentTextService,
                TEXTSERVICE_LANGID, GUID_WeaselFluentProfile, FALSE));
    }
}
