#include "ipc_client.h"

IpcClient& IpcClient::instance() {
    static IpcClient s_inst;
    return s_inst;
}

bool IpcClient::sendKey(DWORD vkCode, bool isKeyDown, const RECT& caretRect, HWND hwnd, IpcKeyResponse* pResponse) {
    if (!pResponse) return false;
    memset(pResponse, 0, sizeof(IpcKeyResponse));

    IpcKeyRequest req = {};
    req.msgType = IPC_MSG_KEY;
    req.vkCode = vkCode;
    req.isKeyDown = isKeyDown ? 1 : 0;
    req.caretRect = caretRect;
    req.hwnd = reinterpret_cast<uint64_t>(hwnd);

    // Use fast CallNamedPipeW with 150ms timeout and busy retry
    DWORD bytesRead = 0;
    BOOL ok = CallNamedPipeW(
        weaselPipeName(),
        &req,
        sizeof(req),
        pResponse,
        sizeof(IpcKeyResponse),
        &bytesRead,
        150
    );

    if (!ok && GetLastError() == ERROR_PIPE_BUSY) {
        if (WaitNamedPipeW(weaselPipeName(), 100)) {
            ok = CallNamedPipeW(
                weaselPipeName(),
                &req,
                sizeof(req),
                pResponse,
                sizeof(IpcKeyResponse),
                &bytesRead,
                150
            );
        }
    }

    return ok && bytesRead == sizeof(*pResponse) && pResponse->commitLen < 128;
}

void IpcClient::notifyActivate(HWND hwnd) {
    IpcKeyRequest req = {};
    req.msgType = IPC_MSG_ACTIVATE;
    req.hwnd = reinterpret_cast<uint64_t>(hwnd);

    DWORD bytesRead = 0;
    IpcKeyResponse resp = {};
    CallNamedPipeW(weaselPipeName(), &req, sizeof(req), &resp, sizeof(resp), &bytesRead, 50);
}

void IpcClient::notifyDeactivate() {
    IpcKeyRequest req = {};
    req.msgType = IPC_MSG_DEACTIVATE;

    DWORD bytesRead = 0;
    IpcKeyResponse resp = {};
    CallNamedPipeW(weaselPipeName(), &req, sizeof(req), &resp, sizeof(resp), &bytesRead, 50);
}
