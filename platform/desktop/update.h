// New versions: asks GitHub whether there is one (when the program starts, if the user has not switched it off, or by the button), shows what has changed and
// installs it only when the user says so.
#pragma once
#include <atomic>
#include <functional>
#include <future>
#include <string>
#include <vector>

namespace vxe {

class Updater {
public:
    static Updater& get();
    /** Once in a frame, over everything else: the window that says that there is something new. */
    void frame();
    /** The rows in the settings. */
    void settingsRows(float width);
    /** Phones: gives a package to the system, which asks the user once more. */
    std::function<void(const std::string&)> installPackage;
    /** The program has to end for this; what is to be started then. */
    bool wantsQuit = false;
    void afterQuit();

private:
    enum Kind { Setup, Package, Source, Page };         // the installer of Windows, an APK, a copy built from the repository, everything else
    struct News { std::string error, commit, file, sum; double size = 0; std::vector<std::string> changes; bool none = false, newer = false; };
    static Kind kind();
    static News ask();
    void look(bool loud);
    void take();
    void list(float height);
    std::future<News> asking;
    std::future<std::string> loading;
    std::atomic<uint64_t> got{0};
    News news;
    std::string said, ready;
    bool started = false, loud = false, open = false, good = true;
};

}  // namespace vxe
