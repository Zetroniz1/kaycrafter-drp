#include <string>
#include <chrono>
#include <sstream>

// Низкоуровневые типы Windows API без подключения windows.h
typedef void* HANDLE;
typedef unsigned long DWORD;
typedef int BOOL;

extern "C" {
    __declspec(dllimport) HANDLE __stdcall CreateFileA(const char*, DWORD, DWORD, void*, DWORD, DWORD, HANDLE);
    __declspec(dllimport) BOOL __stdcall WriteFile(HANDLE, const void*, DWORD, DWORD*, void*);
    __declspec(dllimport) BOOL __stdcall CloseHandle(HANDLE);
    __declspec(dllimport) void __stdcall Sleep(DWORD);
    __declspec(dllimport) DWORD __stdcall GetCurrentProcessId();
}

// Глобальный дескриптор канала связи
HANDLE discord_pipe = (HANDLE)-1;

// Низкоуровневая отправка сырых байт в пайп Discord
bool SendPacketToDiscord(unsigned int opcode, const std::string& payload) {
    if (discord_pipe == (HANDLE)-1) return false;

    unsigned int len = payload.length();
    DWORD written = 0;

    // Формат пакета Discord IPC: [Опкод 4 байта] -> [Длина 4 байта] -> [JSON]
    if (!WriteFile(discord_pipe, &opcode, 4, &written, NULL) || written != 4) return false;
    if (!WriteFile(discord_pipe, &len, 4, &written, NULL) || written != 4) return false;
    if (!WriteFile(discord_pipe, payload.c_str(), len, &written, NULL) || written != len) return false;

    return true;
}

// Авторизация в Discord с микропаузой для обработки
bool ConnectToDiscord(const std::string& client_id) {
    for (int i = 0; i < 10; ++i) {
        std::string name = "\\\\.\\pipe\\discord-ipc-" + std::to_string(i);

        // Открываем канал связи в синхронном режиме на чтение/запись
        discord_pipe = CreateFileA(name.c_str(), 0x80000000L | 0x40000000L, 0, NULL, 3, 0, NULL);
        if (discord_pipe != (HANDLE)-1) break;
    }

    if (discord_pipe == (HANDLE)-1) {
        return false;
    }

    // Этап 1: Отправляем Handshake (Опкод 0)
    std::string handshake = "{\"v\":1,\"client_id\":\"" + client_id + "\"}";
    if (!SendPacketToDiscord(0, handshake)) {
        CloseHandle(discord_pipe);
        discord_pipe = (HANDLE)-1;
        return false;
    }

    // КРИТИЧЕСКИЙ СДВИГ: Даем Discord 1 секунду на авторизацию приложения в системе
    Sleep(1000);

    return true;
}

// Отправка игровой активности
bool SendPresenceData(const std::string& json_activity) {
    std::string nonce = std::to_string(std::chrono::system_clock::now().time_since_epoch().count());
    std::string payload = "{\"cmd\":\"SET_ACTIVITY\",\"args\":{\"pid\":" + std::to_string(GetCurrentProcessId()) +
                          ",\"activity\":" + json_activity + "},\"nonce\":\"" + nonce + "\"}";
    return SendPacketToDiscord(1, payload); // Опкод 1 для отправки данных фрейма
}

int main() {

    // !!! СЮДА ВСТАВЬТЕ ВАШ ЧИСЛОВОЙ APPLICATION ID ИЗ DISCORD DEVELOPER PORTAL !!!
    std::string my_app_id = "1526209254250385459";

    // Если Discord закрыт на ПК, тихо завершаем работу приложения
    if (!ConnectToDiscord(my_app_id)) {
        return 1;
    }

    // Время для счетчика "Прошло времени"
    long long start_timestamp = std::chrono::duration_cast<std::chrono::seconds>(
        std::chrono::system_clock::now().time_since_epoch()
    ).count();

    // Строка: "Версия 1.12.2, IP 213.152.43.100:25985" в байтах UTF-8
    std::string text_details = "\xD0\x92\xD0\xB5\xD1\x80\xD1\x81\xD0\xB8\xD1\x8F\x20\x31\x2E\x31\x32\x2E\x32\x2C\x20\x49\x50\x20\x32\x31\x33\x2E\x31\x35\x32\x2E\x34\x33\x2E\x31\x30\x30\x3A\x32\x35\x39\x38\x35";

    while (true) {
        std::stringstream json_stream;
        json_stream << "{"
                    << "\"details\":\"" << text_details << "\","
                    << "\"timestamps\":{\"start\":" << start_timestamp << "}"
                    << "}";

        // Если отправка не удалась (например, Discord закрыли), выходим из программы
        if (!SendPresenceData(json_stream.str())) {
            break;
        }

        // Интервал обновления статуса — 15 секунд (ограничение Discord API)
        Sleep(15000);
    }

    if (discord_pipe != (HANDLE)-1) {
        CloseHandle(discord_pipe);
    }

    return 0;
}
