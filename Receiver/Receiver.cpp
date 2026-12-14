#include <windows.h>
#include <iostream>
#include <string>
#include <vector>
#include <cstdlib>
#include <cstring>

const char* ENV_VAR_NAME = "Шатерник";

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

std::string getSenderExePath() {
    char modulePath[MAX_PATH] = {};
    GetModuleFileNameA(nullptr, modulePath, MAX_PATH);
    std::string path(modulePath);
    size_t pos = path.find_last_of("\\/");
    if (pos != std::string::npos) {
        return path.substr(0, pos + 1) + "Sender.exe";
    }
    return "Sender.exe";
}

bool getFileNameFromEnv(std::string& outFileName) {
    char* buffer = nullptr;
    size_t bufferCount = 0;
    errno_t err = _dupenv_s(&buffer, &bufferCount, ENV_VAR_NAME);

    if (err != 0 || buffer == nullptr || bufferCount == 0 || buffer[0] == '\0') {
        if (buffer != nullptr) {
            free(buffer);
        }
        return false;
    }

    outFileName = buffer;
    free(buffer);
    return true;
}

std::string chooseFileName() {
    while (true) {
        std::cout << "Выберите способ задания имени бинарного файла:\n"
            << "  1. Ввести название файла с консоли\n"
            << "  2. Получить название файла из переменной среды (" << ENV_VAR_NAME << ")\n"
            << "Ваш выбор: ";

        int choice = 0;
        if (!(std::cin >> choice)) {
            std::cin.clear();
            std::cin.ignore(10000, '\n');
            std::cout << "Некорректный ввод. Повторите попытку.\n\n";
            continue;
        }
        std::cin.ignore(10000, '\n');

        if (choice == 1) {
            std::string fileName;
            std::cout << "Введите имя бинарного файла: ";
            std::getline(std::cin, fileName);
            if (!fileName.empty()) {
                return fileName;
            }
            std::cout << "Имя файла не может быть пустым.\n\n";
        }
        else if (choice == 2) {
            std::string fileName;
            if (getFileNameFromEnv(fileName)) {
                std::cout << "Имя файла получено из переменной среды: " << fileName << "\n";
                return fileName;
            }
            else {
                std::cout << "Ошибка: переменная среды \"" << ENV_VAR_NAME
                    << "\" не найдена или пуста.\n"
                    << "Создайте её или выберите ввод с консоли.\n\n";
            }
        }
        else {
            std::cout << "Неизвестный пункт меню. Выберите 1 или 2.\n\n";
        }
    }
}

int main() {
    setlocale(LC_ALL, "Russian");
    SetConsoleCP(1251);
    SetConsoleOutputCP(1251);

    std::string fileName = chooseFileName();

    int capacity = 0;
    while (capacity <= 0) {
        std::cout << "Введите количество записей в бинарном файле: ";
        if (!(std::cin >> capacity) || capacity <= 0) {
            std::cin.clear();
            std::cin.ignore(10000, '\n');
            std::cout << "Количество записей должно быть положительным целым числом.\n";
            capacity = 0;
        }
    }

    HANDLE hFile = CreateFileA(
        fileName.c_str(),
        GENERIC_READ | GENERIC_WRITE,
        FILE_SHARE_READ | FILE_SHARE_WRITE,
        nullptr,
        CREATE_ALWAYS,
        FILE_ATTRIBUTE_NORMAL,
        nullptr
    );

    if (hFile == INVALID_HANDLE_VALUE) {
        std::cerr << "Ошибка создания файла \"" << fileName << "\". Код ошибки: "
            << GetLastError() << "\n";
        return 1;
    }

    QueueHeader header{ capacity, 0, 0 };
    DWORD bytesWritten = 0;
    if (!WriteFile(hFile, &header, sizeof(QueueHeader), &bytesWritten, nullptr)) {
        std::cerr << "Ошибка записи заголовка файла.\n";
        CloseHandle(hFile);
        return 1;
    }

    Message emptyMsg{};
    for (int i = 0; i < capacity; ++i) {
        if (!WriteFile(hFile, &emptyMsg, sizeof(Message), &bytesWritten, nullptr)) {
            std::cerr << "Ошибка инициализации записей файла.\n";
            CloseHandle(hFile);
            return 1;
        }
    }
    FlushFileBuffers(hFile);

    int senderCount = 0;
    while (senderCount <= 0) {
        std::cout << "Введите количество процессов Sender: ";
        if (!(std::cin >> senderCount) || senderCount <= 0) {
            std::cin.clear();
            std::cin.ignore(10000, '\n');
            std::cout << "Количество процессов должно быть положительным целым числом.\n";
            senderCount = 0;
        }
    }

    HANDLE hMutex = CreateMutexA(nullptr, FALSE, MUTEX_NAME);
    HANDLE hFullSem = CreateSemaphoreA(nullptr, 0, capacity, FULL_SEM_NAME);
    HANDLE hEmptySem = CreateSemaphoreA(nullptr, capacity, capacity, EMPTY_SEM_NAME);
    HANDLE hReadySem = CreateSemaphoreA(nullptr, 0, senderCount, READY_SEM_NAME);

    if (!hMutex || !hFullSem || !hEmptySem || !hReadySem) {
        std::cerr << "Ошибка создания объектов синхронизации. Код ошибки: "
            << GetLastError() << "\n";
        if (hMutex) CloseHandle(hMutex);
        if (hFullSem) CloseHandle(hFullSem);
        if (hEmptySem) CloseHandle(hEmptySem);
        if (hReadySem) CloseHandle(hReadySem);
        CloseHandle(hFile);
        return 1;
    }

    std::string senderPath = getSenderExePath();
    std::vector<PROCESS_INFORMATION> processes;
    processes.reserve(senderCount);

    for (int i = 0; i < senderCount; ++i) {
        STARTUPINFOA si{};
        si.cb = sizeof(si);
        PROCESS_INFORMATION pi{};

        std::string cmdLine = "\"" + senderPath + "\" \"" + fileName + "\"";
        std::vector<char> cmdBuf(cmdLine.begin(), cmdLine.end());
        cmdBuf.push_back('\0');

        if (!CreateProcessA(
            nullptr,
            cmdBuf.data(),
            nullptr,
            nullptr,
            FALSE,
            CREATE_NEW_CONSOLE,
            nullptr,
            nullptr,
            &si,
            &pi)) {
            std::cerr << "Ошибка запуска процесса Sender #" << (i + 1)
                << ". Код ошибки: " << GetLastError() << "\n";
        }
        else {
            processes.push_back(pi);
        }
    }

    std::cout << "Ожидание готовности всех процессов Sender (" << processes.size() << ")...\n";
    for (size_t i = 0; i < processes.size(); ++i) {
        WaitForSingleObject(hReadySem, INFINITE);
    }
    std::cout << "Все процессы Sender готовы к работе.\n\n";

    bool running = true;
    while (running) {
        std::cout << "Команды Receiver:\n"
            << "  1. Прочитать сообщение из файла\n"
            << "  2. Завершить работу\n"
            << "Ваш выбор: ";

        int cmd = 0;
        if (!(std::cin >> cmd)) {
            std::cin.clear();
            std::cin.ignore(10000, '\n');
            continue;
        }

        if (cmd == 1) {
            std::cout << "Ожидание сообщения...\n";
            WaitForSingleObject(hFullSem, INFINITE);
            WaitForSingleObject(hMutex, INFINITE);

            QueueHeader curHeader{};
            DWORD bytesRead = 0;
            SetFilePointer(hFile, 0, nullptr, FILE_BEGIN);
            ReadFile(hFile, &curHeader, sizeof(QueueHeader), &bytesRead, nullptr);

            LONG offset = static_cast<LONG>(sizeof(QueueHeader) + curHeader.head * sizeof(Message));
            SetFilePointer(hFile, offset, nullptr, FILE_BEGIN);

            Message msg{};
            ReadFile(hFile, &msg, sizeof(Message), &bytesRead, nullptr);
            msg.text[MAX_MSG_LEN - 1] = '\0';

            curHeader.head = (curHeader.head + 1) % curHeader.capacity;
            SetFilePointer(hFile, 0, nullptr, FILE_BEGIN);
            WriteFile(hFile, &curHeader, sizeof(QueueHeader), &bytesWritten, nullptr);
            FlushFileBuffers(hFile);

            ReleaseMutex(hMutex);
            ReleaseSemaphore(hEmptySem, 1, nullptr);

            std::cout << "Получено сообщение: \"" << msg.text << "\"\n\n";
        }
        else if (cmd == 2) {
            running = false;
        }
        else {
            std::cout << "Неизвестная команда.\n\n";
        }
    }

    for (PROCESS_INFORMATION& pi : processes) {
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
    }
    CloseHandle(hReadySem);
    CloseHandle(hEmptySem);
    CloseHandle(hFullSem);
    CloseHandle(hMutex);
    CloseHandle(hFile);

    std::cout << "Процесс Receiver завершил работу.\n";
    return 0;
}