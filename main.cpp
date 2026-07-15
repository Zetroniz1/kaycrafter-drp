#include <windows.h>
#include <string>
#include <chrono>
#include <sstream>

// Глобальный дескриптор канала связи с Discord
HANDLE hPipe = INVALID_HANDLE_VALUE;

// Функция для конвертации строки UTF-8 (для Discord) из широкой строки
std::string ToUTF8(const std::wstring& wstr) {
    if (wstr.empty()) return std::string();
    int size_needed = WideCharToMultiByte(CP_UTF8, 0, wstr.c_str(), (int)wstr.size(), NULL, 0, NULL, NULL);
    std::string strTo(size_needed, 0);
    WideCharToMultiByte(CP_UTF8, 0, wstr.c_str(), (int)wstr.size(), &strTo, size_needed, NULL, NULL);
    return strTo;
}

// Функция для отправки пакета в Discord
bool WritePacket(uint32_t opcode, const std::string& jsonPayload) {
    if (hPipe == INVALID_HANDLE_VALUE) return false;

    uint32_t length = jsonPayload.length();
    DWORD bytesWritten;

    if (!WriteFile(hPipe, &opcode, 4, &bytesWritten, NULL) || bytesWritten != 4) return false;
    if (!WriteFile(hPipe, &length, 4, &bytesWritten, NULL) || bytesWritten != 4) return false;
    if (!WriteFile(hPipe, jsonPayload.c_str(), length, &bytesWritten, NULL) || bytesWritten != length) return false;

    return true;
}

// Инициализация связи с Discord
bool DiscordHandshake(const std::string& appId) {
    for (int i = 0; i < 10; ++i) {
        std::wstring pipeName = L"\\\\.\\pipe\\discord-ipc-" + std::to_wstring(i);
        hPipe = CreateFileW(pipeName.c_str(), GENERIC_READ | GENERIC_WRITE, 0, NULL, OPEN_EXISTING, 0, NULL);
        if (hPipe != INVALID_HANDLE_VALUE) break;
    }

    if (hPipe == INVALID_HANDLE_VALUE) return false;

    std::string handshakeJson = "{\"v\":1,\"client_id\":\"" + appId + "\"}";
    return WritePacket(0, handshakeJson);
}

// Отправка статуса
bool UpdateDiscordPresence(const std::string& jsonDetails) {
    std::string nonce = std::to_string(std::chrono::system_clock::now().time_since_epoch().count());
    std::string payload = "{\"cmd\":\"SET_ACTIVITY\",\"args\":{\"pid\":" + std::to_string(GetCurrentProcessId()) +
                          ",\"activity\":" + jsonDetails + "},\"nonce\":\"" + nonce + "\"}";
    return WritePacket(1, payload);
}

int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE hPrevInstance, LPSTR lpCmdLine, int nCmdShow) {

    // !!! ЗАМЕНИТЕ НА ВАШ РЕАЛЬНЫЙ APPLICATION ID ИЗ DISCORD DEVELOPER PORTAL !!!
    std::string appId = "1526209254250385459";

    // Пытаемся подключиться к Discord. Если не запущен, тихо выходим без ошибок.
    if (!DiscordHandshake(appId)) {
        return 1;
    }

    long long startTime = std::chrono::duration_cast<std::chrono::seconds>(
        std::chrono::system_clock::now().time_since_epoch()
    ).count();

    while (true) {
        // "Версия 1.12.2, IP 213.152.43.100:25985"
        std::wstring detailsText = L"\u0412\u0435\u0440\u0441\u0438\u044f 1.12.2, IP 213.152.43.100:25985";

        // Оставляем пустым или можно написать что-то дополнительное (например, L"Выживание")
        std::wstring stateText = L"С минимумом плагинов, без донатов и приватов.";

        std::string utf8Details = ToUTF8(detailsText);
        std::string utf8State = ToUTF8(stateText);

        std::stringstream json;
        json << "{"
             << "\"details\":\"" << utf8Details << "\",";

        if (!utf8State.empty()) {
            json << "\"state\":\"" << utf8State << "\",";
        }

        json << "\"timestamps\":{\"start\":" << startTime << "}"
             << "}";

        // Если Discord закрыли, выходим из цикла
        if (!UpdateDiscordPresence(json.str())) {
            break;
        }

        // Обновление каждые 15 секунд
        Sleep(15000);
    }

    if (hPipe != INVALID_HANDLE_VALUE) {
        CloseHandle(hPipe);
    }

    return 0;
}
