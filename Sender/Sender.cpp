#include <windows.h>
#include <iostream>
#include <string>
#include <cstring>

const char* MUTEX_NAME = "Lab4_FileMutex";
const char* FULL_SEM_NAME = "Lab4_FullSemaphore";
const char* EMPTY_SEM_NAME = "Lab4_EmptySemaphore";
const char* READY_SEM_NAME = "Lab4_ReadySemaphore";

constexpr size_t MAX_MSG_LEN = 20; 

struct QueueHeader {
    int capacity;
    int head;
    int tail;
};

struct Message {
    char text[MAX_MSG_LEN];
};

int main(int argc, char* argv[]) {
    SetConsoleCP(1251);
    SetConsoleOutputCP(1251);

    if (argc < 2) {
        std::cerr << "Ошибка: не передано имя файла через командную строку.\n";
        system("pause");
        return 1;
    }

    const char* fileName = argv[1];

    HANDLE hFile = CreateFileA(
        fileName,
        GENERIC_READ | GENERIC_WRITE,
        FILE_SHARE_READ | FILE_SHARE_WRITE,
        nullptr,
        OPEN_EXISTING,
        FILE_ATTRIBUTE_NORMAL,
        nullptr
    );

    if (hFile == INVALID_HANDLE_VALUE) {
        std::cerr << "Ошибка открытия файла \"" << fileName << "\". Код ошибки: "
            << GetLastError() << "\n";
        system("pause");
        return 1;
    }

    HANDLE hMutex = OpenMutexA(MUTEX_ALL_ACCESS, FALSE, MUTEX_NAME);
    HANDLE hFullSem = OpenSemaphoreA(SEMAPHORE_ALL_ACCESS, FALSE, FULL_SEM_NAME);
    HANDLE hEmptySem = OpenSemaphoreA(SEMAPHORE_ALL_ACCESS, FALSE, EMPTY_SEM_NAME);
    HANDLE hReadySem = OpenSemaphoreA(SEMAPHORE_ALL_ACCESS, FALSE, READY_SEM_NAME);

    if (!hMutex || !hFullSem || !hEmptySem || !hReadySem) {
        std::cerr << "Ошибка открытия объектов синхронизации. Код ошибки: "
            << GetLastError() << "\n";
        if (hMutex) CloseHandle(hMutex);
        if (hFullSem) CloseHandle(hFullSem);
        if (hEmptySem) CloseHandle(hEmptySem);
        if (hReadySem) CloseHandle(hReadySem);
        CloseHandle(hFile);
        system("pause");
        return 1;
    }

    ReleaseSemaphore(hReadySem, 1, nullptr);
    std::cout << "Процесс Sender готов к работе. Файл: " << fileName << "\n\n";

    bool running = true;
    while (running) {
        std::cout << "Команды Sender:\n"
            << "  1. Отправить сообщение процессу Receiver\n"
            << "  2. Прекратить работу\n"
            << "Ваш выбор: ";

        int cmd = 0;
        if (!(std::cin >> cmd)) {
            std::cin.clear();
            std::cin.ignore(10000, '\n');
            continue;
        }
        std::cin.ignore(10000, '\n');

        if (cmd == 1) {
            std::string input;
            std::cout << "Введите текст сообщения (меньше 20 символов): ";
            std::getline(std::cin, input);

            if (input.size() >= MAX_MSG_LEN) {
                std::cout << "Ошибка: длина сообщения должна быть меньше 20 символов (получено "
                    << input.size() << ").\n\n";
                continue;
            }

            std::cout << "Ожидание свободного места в очереди...\n";
            WaitForSingleObject(hEmptySem, INFINITE);
            WaitForSingleObject(hMutex, INFINITE);

            QueueHeader header{};
            DWORD bytesRead = 0;
            DWORD bytesWritten = 0;
            SetFilePointer(hFile, 0, nullptr, FILE_BEGIN);
            ReadFile(hFile, &header, sizeof(QueueHeader), &bytesRead, nullptr);

            LONG offset = static_cast<LONG>(sizeof(QueueHeader) + header.tail * sizeof(Message));
            SetFilePointer(hFile, offset, nullptr, FILE_BEGIN);

            Message msg{};
            std::memcpy(msg.text, input.data(), input.size());
            msg.text[input.size()] = '\0';

            WriteFile(hFile, &msg, sizeof(Message), &bytesWritten, nullptr);

            header.tail = (header.tail + 1) % header.capacity;
            SetFilePointer(hFile, 0, nullptr, FILE_BEGIN);
            WriteFile(hFile, &header, sizeof(QueueHeader), &bytesWritten, nullptr);
            FlushFileBuffers(hFile);

            ReleaseMutex(hMutex);
            ReleaseSemaphore(hFullSem, 1, nullptr);

            std::cout << "Сообщение отправлено.\n\n";
        }
        else if (cmd == 2) {
            running = false;
        }
        else {
            std::cout << "Неизвестная команда.\n\n";
        }
    }

    CloseHandle(hReadySem);
    CloseHandle(hEmptySem);
    CloseHandle(hFullSem);
    CloseHandle(hMutex);
    CloseHandle(hFile);

    std::cout << "Процесс Sender завершил работу.\n";
    return 0;
}