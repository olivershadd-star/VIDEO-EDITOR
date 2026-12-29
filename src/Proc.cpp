#include "Proc.h"
#if JUCE_WINDOWS
 #ifndef NOMINMAX
  #define NOMINMAX
 #endif
 #include <windows.h>
#else
 #include <csignal>
 #include <fcntl.h>
 #include <sys/wait.h>
 #include <unistd.h>
#endif

namespace pf
{
static juce::File testUserFolder;
void setUserFolderForTests (const juce::File& f) { testUserFolder = f; }

juce::File appFolder() { return juce::File::getSpecialLocation (juce::File::currentExecutableFile).getParentDirectory(); }
juce::File toolFile (const juce::String& name) { return appFolder().getChildFile ("Outils").getChildFile (name); }

juce::File modelFolder()
{
    const auto env = juce::SystemStats::getEnvironmentVariable ("PICTUREFORGE_IA", {});
    if (env.isNotEmpty()) return juce::File (env);
    return appFolder().getChildFile ("IA");
}

juce::File userFolder()
{
    if (testUserFolder != juce::File()) return testUserFolder;
    return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("ANKS Labs").getChildFile ("Picture Forge");
}

juce::File ffmpegFile()
{
   #if JUCE_WINDOWS
    return toolFile ("ffmpeg.exe");
   #else
    const auto local = toolFile ("ffmpeg");
    if (local.existsAsFile()) return local;
    for (auto* p : { "/usr/local/bin/ffmpeg", "/usr/bin/ffmpeg" })
        if (juce::File (p).existsAsFile()) return juce::File (p);
    return local;
   #endif
}

Proc::~Proc() { kill(); }

bool Proc::readFully (void* dest, size_t bytes)
{
    auto* d = static_cast<char*> (dest);
    while (bytes > 0)
    {
        const int n = readSome (d, (int) juce::jmin (bytes, (size_t) 1 << 20));
        if (n <= 0) return false;
        d += n;
        bytes -= (size_t) n;
    }
    return true;
}

juce::String Proc::runForText (const juce::StringArray& args, bool errors, int* exitCode)
{
    Proc p;
    if (! p.start (args, errors ? readErrors : read))
    {
        if (exitCode) *exitCode = -1;
        return {};
    }
    juce::MemoryOutputStream out;
    char buf[8192];
    for (int n; (n = p.readSome (buf, sizeof (buf))) > 0;) out.write (buf, (size_t) n);
    const int code = p.wait();
    if (exitCode) *exitCode = code;
    return out.toUTF8();
}

#if JUCE_WINDOWS
static juce::String quote (const juce::String& a)
{
    if (a.isNotEmpty() && ! a.containsAnyOf (" \t\"&'()")) return a;
    juce::String out ("\"");
    int slashes = 0;
    for (auto c : a)
    {
        if (c == '\\') { ++slashes; continue; }
        if (c == '"') { out << juce::String::repeatedString ("\\", slashes * 2 + 1) << "\""; }
        else { out << juce::String::repeatedString ("\\", slashes) << juce::String::charToString (c); }
        slashes = 0;
    }
    return out + juce::String::repeatedString ("\\", slashes * 2) + "\"";
}

bool Proc::start (const juce::StringArray& args, int mode)
{
    kill();
    SECURITY_ATTRIBUTES sa { sizeof (sa), nullptr, TRUE };
    HANDLE childOut = nullptr, childIn = nullptr, r = nullptr, w = nullptr;
    HANDLE nul = CreateFileW (L"NUL", GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa, OPEN_EXISTING, 0, nullptr);
    if (mode & (read | readErrors))
    {
        if (! CreatePipe (&r, &childOut, &sa, 1 << 22)) { CloseHandle (nul); return false; }
        SetHandleInformation (r, HANDLE_FLAG_INHERIT, 0);
    }
    if (mode & write)
    {
        if (! CreatePipe (&childIn, &w, &sa, 1 << 22)) { CloseHandle (nul); return false; }
        SetHandleInformation (w, HANDLE_FLAG_INHERIT, 0);
    }

    // Seuls ces trois acces sont transmis : sans cela, deux FFmpeg lances ensemble se bloquent l'un l'autre.
    STARTUPINFOEXW si {};
    si.StartupInfo.cb = sizeof (si);
    si.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
    si.StartupInfo.hStdInput = childIn ? childIn : nul;
    si.StartupInfo.hStdOutput = (mode & read) ? childOut : nul;
    si.StartupInfo.hStdError = (mode & readErrors) ? childOut : nul;
    std::vector<HANDLE> handles { nul };
    if (childIn) handles.push_back (childIn);
    if (childOut) handles.push_back (childOut);
    SIZE_T size = 0;
    InitializeProcThreadAttributeList (nullptr, 1, 0, &size);
    std::vector<char> attributes (size);
    si.lpAttributeList = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST> (attributes.data());
    InitializeProcThreadAttributeList (si.lpAttributeList, 1, 0, &size);
    UpdateProcThreadAttribute (si.lpAttributeList, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST, handles.data(), handles.size() * sizeof (HANDLE), nullptr, nullptr);

    juce::StringArray q;
    for (auto& a : args) q.add (quote (a));
    std::wstring line (q.joinIntoString (" ").toWideCharPointer());
    PROCESS_INFORMATION pi {};
    const BOOL ok = CreateProcessW (nullptr, line.data(), nullptr, nullptr, TRUE,
                                    CREATE_NO_WINDOW | EXTENDED_STARTUPINFO_PRESENT | BELOW_NORMAL_PRIORITY_CLASS,
                                    nullptr, nullptr, &si.StartupInfo, &pi);
    DeleteProcThreadAttributeList (si.lpAttributeList);
    if (childOut) CloseHandle (childOut);
    if (childIn) CloseHandle (childIn);
    CloseHandle (nul);
    if (! ok)
    {
        if (r) CloseHandle (r);
        if (w) CloseHandle (w);
        return false;
    }
    CloseHandle (pi.hThread);
    process = pi.hProcess;
    readEnd = r;
    writeEnd = w;
    running = true;
    return true;
}

int Proc::readSome (void* dest, int maxBytes)
{
    DWORD n = 0;
    if (readEnd == nullptr || ! ReadFile (readEnd, dest, (DWORD) maxBytes, &n, nullptr)) return 0;
    return (int) n;
}

bool Proc::writeFully (const void* data, size_t bytes)
{
    auto* d = static_cast<const char*> (data);
    while (bytes > 0)
    {
        DWORD n = 0;
        if (writeEnd == nullptr || ! WriteFile (writeEnd, d, (DWORD) juce::jmin (bytes, (size_t) 1 << 20), &n, nullptr) || n == 0) return false;
        d += n;
        bytes -= n;
    }
    return true;
}

void Proc::closeWrite() { if (writeEnd) CloseHandle (writeEnd); writeEnd = nullptr; }
void Proc::closeRead()  { if (readEnd) CloseHandle (readEnd); readEnd = nullptr; }

int Proc::wait()
{
    closeWrite();
    if (! running) return -1;
    closeRead();
    WaitForSingleObject (process, INFINITE);
    DWORD code = 1;
    GetExitCodeProcess (process, &code);
    CloseHandle (process);
    process = nullptr;
    running = false;
    return (int) code;
}

bool Proc::finished (int ms) { return ! running || WaitForSingleObject (process, (DWORD) ms) == WAIT_OBJECT_0; }

void Proc::kill()
{
    if (running) TerminateProcess (process, 9);
    wait();
    closeRead();
}
#else
bool Proc::start (const juce::StringArray& args, int mode)
{
    kill();
    signal (SIGPIPE, SIG_IGN);
    int out[2] { -1, -1 }, in[2] { -1, -1 };
    if ((mode & (read | readErrors)) && pipe2 (out, O_CLOEXEC) != 0) return false;
    if ((mode & write) && pipe2 (in, O_CLOEXEC) != 0) return false;
    std::vector<std::string> store;
    for (auto& a : args) store.push_back (a.toStdString());
    std::vector<char*> argv;
    for (auto& s : store) argv.push_back (s.data());
    argv.push_back (nullptr);
    pid = fork();
    if (pid == 0)
    {
        const int nul = open ("/dev/null", O_RDWR);
        dup2 ((mode & write) ? in[0] : nul, 0);
        dup2 ((mode & read) ? out[1] : nul, 1);
        dup2 ((mode & readErrors) ? out[1] : nul, 2);
        execv (argv[0], argv.data());
        _exit (127);
    }
    if (out[1] >= 0) close (out[1]);
    if (in[0] >= 0) close (in[0]);
    readEnd = out[0];
    writeEnd = in[1];
    running = pid > 0;
    return running;
}

int Proc::readSome (void* dest, int maxBytes)
{
    if (readEnd < 0) return 0;
    const auto n = ::read (readEnd, dest, (size_t) maxBytes);
    return n > 0 ? (int) n : 0;
}

bool Proc::writeFully (const void* data, size_t bytes)
{
    auto* d = static_cast<const char*> (data);
    while (bytes > 0)
    {
        const auto n = writeEnd < 0 ? -1 : ::write (writeEnd, d, bytes);
        if (n <= 0) return false;
        d += n;
        bytes -= (size_t) n;
    }
    return true;
}

void Proc::closeWrite() { if (writeEnd >= 0) close (writeEnd); writeEnd = -1; }
void Proc::closeRead()  { if (readEnd >= 0) close (readEnd); readEnd = -1; }

int Proc::wait()
{
    closeWrite();
    if (! running) return -1;
    closeRead();
    int status = 0;
    waitpid (pid, &status, 0);
    running = false;
    return WIFEXITED (status) ? WEXITSTATUS (status) : -1;
}

bool Proc::finished (int ms)
{
    for (int t = 0; running; t += 10)
    {
        siginfo_t i {};
        if (waitid (P_PID, (id_t) pid, &i, WEXITED | WNOHANG | WNOWAIT) == 0 && i.si_pid == pid) break;
        if (t >= ms) return false;
        juce::Thread::sleep (10);
    }
    return true;
}

void Proc::kill()
{
    if (running) ::kill (pid, SIGKILL);
    wait();
    closeRead();
}
#endif
}
