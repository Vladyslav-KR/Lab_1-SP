
#include <windows.h>
#include <iostream>
#include <string>
#include <vector>

const wchar_t* EVENT_NAME = L"LabEvent";
const int PROCESS_COUNT = 3;


//               ЗАВДАННЯ 1 — БАЗОВЕ КЕРУВАННЯ ПРОЦЕСОМ
void RunBasicSingleProcess()
{
    STARTUPINFOW si{};
    PROCESS_INFORMATION pi{};
    si.cb = sizeof(si);


    // Команда для запуску — стандартний блокнот Windows
    wchar_t cmdLine[] = L"notepad.exe";

    BOOL ok = CreateProcessW(
        nullptr,      // ім'я виконуваного файлу (nullptr — беремо з cmdLine)
        cmdLine,      // командний рядок
        nullptr,      // дескриптор безпеки процесу (за замовчуванням)
        nullptr,      // дескриптор безпеки потоку (за замовчуванням) 
        FALSE,        // не успадковувати дескриптори  
        0,            // прапори створення (0 — стандартний)
        nullptr,      // середовище (nullptr — успадковувати)
        nullptr,      // робочий каталог (nullptr — успадковувати)
        &si,          // інформація про старт
        &pi           // інформація про створений процес/потік
    );

    if (!ok)
    {
        std::cout << "[Basic] CreateProcess failed. Error = " << GetLastError() << "\n";
        return;
    }

    std::cout << "[Basic] Process started. PID = " << pi.dwProcessId << "\n";

    DWORD wait = WaitForSingleObject(pi.hProcess, 10000);

    DWORD exitCode = 0;

    if (wait == WAIT_TIMEOUT)
    {
        std::cout << "[Basic] Process running for more than 10 seconds. Terminating...\n";
        TerminateProcess(pi.hProcess, 1);
        WaitForSingleObject(pi.hProcess, INFINITE);
    }
    else if (wait == WAIT_OBJECT_0)
    {
        std::cout << "[Basic] Process finished in time.\n";
    }
    else
    {
        std::cout << "[Basic] WaitForSingleObject failed.\n";
    }
    // Отримуємо код завершення процесу
    GetExitCodeProcess(pi.hProcess, &exitCode);

    std::cout << "[Basic] Exit code = " << exitCode
        << (exitCode == 0 ? " (SUCCESS)\n" : " (ERROR)\n");
    // Закриваємо дескриптори
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
}


//                ЗАВДАННЯ 2 — ДОЧІРНІЙ ПРОЦЕС

int RunChild()
{
    std::cout << "[Child] PID " << GetCurrentProcessId() << " started.\n";

    // Відкриваємо вже створену подію за її ім’ям
    HANDLE hEvent = OpenEventW(SYNCHRONIZE, FALSE, EVENT_NAME);
    if (!hEvent)
    {
        std::cout << "[Child] Failed to open event. Error = " << GetLastError() << "\n";
        return 1;
    }

    std::cout << "[Child] Waiting for event signal...\n";

    // Очікуємо, поки батьківський процес подасть сигнал
    DWORD res = WaitForSingleObject(hEvent, INFINITE);

    if (res != WAIT_OBJECT_0)
    {
        std::cout << "[Child] WaitForSingleObject failed.\n";
        CloseHandle(hEvent);
        return 1;
    }

    std::cout << "[Child] Event received. Working for 3 seconds...\n";
    Sleep(3000);

    CloseHandle(hEvent);
    return 0;
}
//              ЗАВДАННЯ 2 — БАТЬКІВСЬКИЙ ПРОЦЕС

int RunParent()
{
    std::cout << "[Parent] Parent process started.\n";

    // Створюємо іменовану подію для синхронізації з дочірніми процесами
    HANDLE hEvent = CreateEventW(nullptr, TRUE, FALSE, EVENT_NAME);
    if (!hEvent)
    {
        std::cout << "[Parent] Failed to create event. Error = " << GetLastError() << "\n";
        return 1;
    }

    wchar_t exePath[MAX_PATH];
    GetModuleFileNameW(nullptr, exePath, MAX_PATH);

    STARTUPINFOW si[PROCESS_COUNT];
    PROCESS_INFORMATION pi[PROCESS_COUNT];
    std::vector<HANDLE> handles;

    for (int i = 0; i < PROCESS_COUNT; ++i)
    {
        ZeroMemory(&si[i], sizeof(si[i]));
        si[i].cb = sizeof(si[i]);
        ZeroMemory(&pi[i], sizeof(pi[i]));

        // Формуємо командний рядок: "шлях_до_нашого_exe" child
        std::wstring cmd = L"\"";
        cmd += exePath;
        cmd += L"\" child";

        // CreateProcessW вимагає змінюваний буфер wchar_t
        std::vector<wchar_t> buf(cmd.begin(), cmd.end());
        buf.push_back(0);

        BOOL ok = CreateProcessW(
            nullptr,
            buf.data(),
            nullptr,
            nullptr,
            FALSE,
            0,
            nullptr,
            nullptr,
            &si[i],
            &pi[i]
        );

        if (!ok)
        {
            std::cout << "[Parent] Failed to create process #" << i << "\n";
        }
        else
        {
            std::cout << "[Parent] Created process #" << i
                << " PID = " << pi[i].dwProcessId << "\n";
            handles.push_back(pi[i].hProcess);
        }
    }

    Sleep(2000);

    std::cout << "[Parent] Sending event signal.\n";
    SetEvent(hEvent);

    const DWORD createdCount = static_cast<DWORD>(handles.size());

    if (createdCount == 0)
    {
        std::cout << "[Parent] No child processes were created.\n";
        CloseHandle(hEvent);
        return 1;
    }

    DWORD wait = WaitForMultipleObjects(createdCount, handles.data(), TRUE, 10000);

    if (wait == WAIT_TIMEOUT)
    {
        std::cout << "[Parent] Some child processes did not finish in 10 seconds. Terminating...\n";

        for (DWORD i = 0; i < createdCount; ++i)
        {
            DWORD exit = 0;
            if (GetExitCodeProcess(handles[i], &exit) && exit == STILL_ACTIVE)
            {
                TerminateProcess(handles[i], 1);
            }
        }

        WaitForMultipleObjects(createdCount, handles.data(), TRUE, INFINITE);
    }
    else if (wait >= WAIT_OBJECT_0 && wait < WAIT_OBJECT_0 + createdCount)
    {
        std::cout << "[Parent] All child processes finished in time.\n";
    }
    else
    {
        std::cout << "[Parent] WaitForMultipleObjects failed. Error = "
            << GetLastError() << "\n";
    }

    // Виведення кодів завершення і закриття дескрипторів
    for (DWORD i = 0; i < createdCount; ++i)
    {
        DWORD exitCode = 0;
        if (!GetExitCodeProcess(handles[i], &exitCode))
        {
            std::cout << "[Parent] Failed to get exit code for process #"
                << i << ". Error = " << GetLastError() << "\n";
        }
        else
        {
            std::cout << "[Parent] Process #" << i
                << " exit = " << exitCode
                << (exitCode == 0 ? " (SUCCESS)\n" : " (ERROR)\n");
        }
    }

    // Закриваємо всі дескриптори процесів
    for (DWORD i = 0; i < createdCount; ++i)
    {
        CloseHandle(handles[i]);
    }

    CloseHandle(hEvent);
    return 0;
}

//                           MAIN

int wmain(int argc, wchar_t* argv[])
{
    if (argc > 1 && wcscmp(argv[1], L"child") == 0)
        return RunChild();

    std::cout << "Choose mode:\n";
    std::cout << "1 - Basic task (single process)\n";
    std::cout << "2 - Advanced task (multiple processes + event)\n";
    std::cout << "Enter choice: ";

    int choice;
    std::cin >> choice;

    if (choice == 1)
        RunBasicSingleProcess();
    else if (choice == 2)
        RunParent();
    else
        std::cout << "Invalid choice.\n";

    return 0;
}

