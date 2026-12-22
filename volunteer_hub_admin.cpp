/*
 * =============================================================================
 *  Bangladesh Volunteer Hub  -  ADMINISTRATOR MODULE (C++17)
 *  Course : SE 133 - Software Development Capstone Project
 * =============================================================================
 *
 *  A standalone console program containing ONLY the Administrator role and
 *  the working functions of the administrator. It reads and writes the SAME
 *  data files (data/admin.txt, data/volunteer.txt, data/industry.txt) as the volunteer and
 *  industry programs, so all three programs work on the same data folder.
 *
 *  Build :  g++ -std=c++17 -O2 -Wall -Wextra -o volunteer_hub_admin volunteer_hub_admin.cpp
 *           (GCC 8 or older may additionally need: -lstdc++fs)
 *  Run   :  ./volunteer_hub_admin
 *
 *  Default administrator (change the password after first login!):
 *           username: admin      password: Admin@123
 *
 *  Requirement coverage (see the SRS):
 *    FR2  Authentication & Login ........ AdminModule::login / logout
 *    FR3  Role-based Access Control ..... login accepts Administrator accounts only
 *    FR5  Organisation Verification ..... AdminModule::verifyOrganisations   (A-R1)
 *    FR14 Dashboard ..................... AdminModule::showDashboard
 *    FR16 Admin Moderation & Audit ...... moderateReports / manageUsers /
 *                                         manageCategories / removeEvent    (A-R2)
 *                                         showImpactReport / showAuditLog   (A-R3)
 *    NFR4 Reliability ................... checkIntegrity / backupData (extra
 *                                         database-administration tools)
 *
 *  Administrator menu:
 *     1. Dashboard                 7. Generate impact report
 *     2. Verify organisations      8. View audit log
 *     3. Moderate reports          9. Data integrity check
 *     4. Manage users             10. Backup data files
 *     5. Manage categories        11. Change password
 *     6. Remove an event          12. Volunteer requests / events (NEW)
 *                                  0. Logout
 *
 *  DATA FILES  : data/admin.txt, data/volunteer.txt, data/industry.txt
 *                READ  = DataStore::load()  (ifstream, all 3 files)
 *                WRITE = DataStore::save()  (ofstream, each record goes to the file
 *                        that owns it; called after every operation)
 *                admin.txt     : admin accounts, reports, audit log, categories
 *                volunteer.txt : volunteer accounts, their applications, feedback, teams
 *                industry.txt  : organisation/corporate accounts, events, certificates
 * =============================================================================
 */

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <cstdint>
#include <ctime>
#include <cstdio>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <map>
#include <random>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

#include <sys/stat.h>
#include <sys/types.h>

#if defined(_WIN32)
#include <conio.h>
#include <direct.h>
#include <io.h>
#else
#include <termios.h>
#include <unistd.h>
#endif

// =============================================================================
//  Utility helpers (strings, dates, hashing, validated console input)
// =============================================================================
namespace util {

/// Thrown when standard input is closed (Ctrl+D / Ctrl+Z / end of piped input).
struct InputClosed {};

/// True when the answers come from the keyboard; false when standard input is a file
/// (for example  program.exe < input.txt).
bool stdinIsTerminal() {
#if defined(_WIN32)
    return _isatty(_fileno(stdin)) != 0;
#else
    return isatty(STDIN_FILENO) != 0;
#endif
}

std::string trim(const std::string& s) {
    const char* ws = " \t\r\n";
    const std::size_t begin = s.find_first_not_of(ws);
    if (begin == std::string::npos) return "";
    const std::size_t end = s.find_last_not_of(ws);
    return s.substr(begin, end - begin + 1);
}

/// Makes free text safe for the '|' separated file format.
std::string sanitize(std::string s) {
    for (char& c : s) {
        if (c == '|') c = '/';
        else if (c == '\n' || c == '\r' || c == '\t') c = ' ';
    }
    return trim(s);
}

std::string toLower(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return s;
}

std::vector<std::string> split(const std::string& s, char delimiter) {
    std::vector<std::string> parts;
    std::string current;
    for (char c : s) {
        if (c == delimiter) {
            parts.push_back(current);
            current.clear();
        } else {
            current += c;
        }
    }
    parts.push_back(current);
    return parts;
}

std::string join(const std::vector<std::string>& fields) {
    std::string line;
    for (std::size_t i = 0; i < fields.size(); ++i) {
        if (i > 0) line += '|';
        line += fields[i];
    }
    return line;
}

std::string formatHours(double hours) {
    std::ostringstream os;
    os << std::fixed << std::setprecision(1) << hours;
    return os.str();
}

std::string today() {
    const std::time_t t = std::time(nullptr);
    char buffer[16];
    std::strftime(buffer, sizeof(buffer), "%Y-%m-%d", std::localtime(&t));
    return buffer;
}

std::string nowStamp() {
    const std::time_t t = std::time(nullptr);
    char buffer[32];
    std::strftime(buffer, sizeof(buffer), "%Y-%m-%d %H:%M:%S", std::localtime(&t));
    return buffer;
}

/// Timestamp usable inside a folder name: YYYYMMDD_HHMMSS.
std::string fileStamp() {
    const std::time_t t = std::time(nullptr);
    char buffer[32];
    std::strftime(buffer, sizeof(buffer), "%Y%m%d_%H%M%S", std::localtime(&t));
    return buffer;
}

// ----------------------------- Password hashing ------------------------------
// Identical to the main application so that stored credentials stay compatible.

std::string toHex(std::uint64_t value) {
    std::ostringstream os;
    os << std::hex << std::setw(16) << std::setfill('0') << value;
    return os.str();
}

std::string generateSalt() {
    static std::mt19937_64 engine{std::random_device{}()};
    return toHex(engine());
}

/// Iterated, salted FNV-1a (64-bit) hash.
std::string hashText(const std::string& text, const std::string& salt) {
    const std::string data = salt + text;
    std::uint64_t hash = 14695981039346656037ULL;  // FNV offset basis
    for (int round = 0; round < 2000; ++round) {
        for (unsigned char c : data) {
            hash ^= c;
            hash *= 1099511628211ULL;  // FNV prime
        }
        hash ^= static_cast<std::uint64_t>(round);
    }
    return toHex(hash);
}

/// Builds the stored credential record "salt:hash".
std::string createPasswordRecord(const std::string& password) {
    const std::string salt = generateSalt();
    return salt + ":" + hashText(password, salt);
}

bool verifyPassword(const std::string& password, const std::string& record) {
    const std::size_t colon = record.find(':');
    if (colon == std::string::npos) return false;
    const std::string salt = record.substr(0, colon);
    return hashText(password, salt) == record.substr(colon + 1);
}

bool strongPassword(const std::string& p) {
    if (p.size() < 6) return false;
    const bool letter = std::any_of(p.begin(), p.end(),
                                    [](unsigned char c) { return std::isalpha(c) != 0; });
    const bool digit = std::any_of(p.begin(), p.end(),
                                   [](unsigned char c) { return std::isdigit(c) != 0; });
    return letter && digit;
}

// ------------------------------ Console input --------------------------------

std::string readLine(const std::string& prompt) {
    std::cout << prompt;
    std::string line;
    if (!std::getline(std::cin, line)) throw InputClosed{};
    const std::string clean = sanitize(line);
    if (!stdinIsTerminal()) std::cout << clean << '\n';  // answers read from input.txt are shown
    return clean;
}

std::string readRequired(const std::string& prompt) {
    while (true) {
        const std::string s = readLine(prompt);
        if (!s.empty()) return s;
        std::cout << "  Input cannot be empty.\n";
    }
}

/// Reads a password exactly as typed (not sanitised, because only its hash is stored).
/// The typed characters are NOT shown: one '*' is printed per character instead.
std::string readPassword(const std::string& prompt) {
    std::cout << prompt << std::flush;
    std::string pw;

#if defined(_WIN32)
    // Windows console: _getch() reads a key without echoing it; we print '*' instead.
    if (_isatty(_fileno(stdin))) {
        while (true) {
            const int ch = _getch();
            if (ch == '\r' || ch == '\n') break;
            if (ch == 3) throw InputClosed{};                // Ctrl+C
            if (ch == 0 || ch == 224) { _getch(); continue; }  // arrow / function key
            if (ch == '\b' || ch == 127) {                    // Backspace
                if (!pw.empty()) { pw.pop_back(); std::cout << "\b \b" << std::flush; }
                continue;
            }
            if (ch >= 32) { pw.push_back(static_cast<char>(ch)); std::cout << '*' << std::flush; }
        }
        std::cout << '\n';
        return pw;
    }
#else
    // Linux / macOS terminal: switch off ECHO and line mode, read key by key, print '*'.
    if (isatty(STDIN_FILENO)) {
        termios original{};
        if (tcgetattr(STDIN_FILENO, &original) == 0) {
            struct Restore {  // always puts the terminal back, even if we throw
                termios saved;
                ~Restore() { tcsetattr(STDIN_FILENO, TCSANOW, &saved); }
            } restore{original};

            termios raw = original;
            raw.c_lflag &= ~static_cast<tcflag_t>(ECHO | ICANON | ISIG);
            raw.c_cc[VMIN] = 1;
            raw.c_cc[VTIME] = 0;
            tcsetattr(STDIN_FILENO, TCSAFLUSH, &raw);

            bool closed = false;
            while (true) {
                char c = 0;
                if (read(STDIN_FILENO, &c, 1) <= 0) { closed = true; break; }
                if (c == '\n' || c == '\r') break;
                if (c == 3 || c == 4) { closed = true; break; }  // Ctrl+C / Ctrl+D
                if (c == 27) {                                   // arrow / Delete key: skip it
                    char next = 0;
                    if (read(STDIN_FILENO, &next, 1) > 0 && (next == '[' || next == 'O')) {
                        char last = 0;
                        while (read(STDIN_FILENO, &last, 1) > 0 && (last < '@' || last > '~')) {}
                    }
                    continue;
                }
                if (c == 127 || c == '\b') {                      // Backspace
                    if (!pw.empty()) { pw.pop_back(); std::cout << "\b \b" << std::flush; }
                    continue;
                }
                if (static_cast<unsigned char>(c) >= 32) {
                    pw.push_back(c);
                    std::cout << '*' << std::flush;
                }
            }
            std::cout << '\n';
            if (closed) throw InputClosed{};
            return pw;
        }
    }
#endif

    // Input is not a terminal (for example piped from a file): read the line normally.
    if (!std::getline(std::cin, pw)) throw InputClosed{};
    if (!pw.empty() && pw.back() == '\r') pw.pop_back();
    if (!stdinIsTerminal()) std::cout << std::string(pw.size(), '*') << '\n';  // never print it
    return pw;
}

int readInt(const std::string& prompt, int lo, int hi) {
    while (true) {
        const std::string s = readLine(prompt);
        try {
            std::size_t pos = 0;
            const int value = std::stoi(s, &pos);
            if (pos == s.size() && value >= lo && value <= hi) return value;
        } catch (const std::exception&) {
        }
        std::cout << "  Please enter a whole number between " << lo << " and " << hi << ".\n";
    }
}

bool confirm(const std::string& prompt) {
    while (true) {
        const std::string s = toLower(readLine(prompt + " (y/n): "));
        if (s == "y" || s == "yes") return true;
        if (s == "n" || s == "no") return false;
        std::cout << "  Please answer y or n.\n";
    }
}

void printHeader(const std::string& title) {
    std::cout << "\n" << std::string(68, '=') << "\n  " << title << "\n"
              << std::string(68, '=') << "\n";
}

/// True only when the program talks to a real console (not when input/output is piped).
bool isInteractive() {
#if defined(_WIN32)
    return _isatty(_fileno(stdin)) && _isatty(_fileno(stdout));
#else
    return isatty(STDIN_FILENO) && isatty(STDOUT_FILENO);
#endif
}

/// Clears the console so the next page starts on a fresh, empty screen.
void clearScreen() {
    if (!isInteractive()) return;  // never write clear codes into a file or pipe
    std::cout << std::flush;
#if defined(_WIN32)
    if (std::system("cls") != 0) std::cout << "\033[2J\033[H";
#else
    if (std::system("clear") != 0) std::cout << "\033[2J\033[H";
#endif
}

/// Waits for Enter so the user can read the result before the screen is cleared.
void pause() {
    if (!isInteractive()) return;
    std::cout << "\nPress Enter to continue..." << std::flush;
    std::string ignored;
    if (!std::getline(std::cin, ignored)) throw InputClosed{};
}

// ----- Small file / folder helpers (plain C++, works with any g++ version) -----------------

/// Joins two path parts with '/' (Windows accepts '/' as well).
std::string joinPath(const std::string& a, const std::string& b) {
    if (a.empty()) return b;
    const char last = a[a.size() - 1];
    if (last == '/' || last == '\\') return a + b;
    return a + "/" + b;
}

/// True when the folder exists.
bool dirExists(const std::string& path) {
    struct stat info;
    return stat(path.c_str(), &info) == 0 && (info.st_mode & S_IFDIR) != 0;
}

/// Creates a folder and every missing parent folder ("data/backups/backup_1").
bool makeDirs(const std::string& path) {
    std::string current;
    for (std::size_t i = 0; i <= path.size(); ++i) {
        if (i == path.size() || path[i] == '/' || path[i] == '\\') {
            const bool driveOnly = (current.size() == 2 && current[1] == ':');
            if (!current.empty() && current != "." && current != ".." && !driveOnly) {
#if defined(_WIN32)
                _mkdir(current.c_str());
#else
                mkdir(current.c_str(), 0755);
#endif
            }
        }
        if (i < path.size()) current += path[i];
    }
    return dirExists(path);
}

/// Copies a file byte by byte (used by the backup). Returns false on any error.
bool copyFile(const std::string& from, const std::string& to) {
    std::ifstream in(from.c_str(), std::ios::binary);
    if (!in) return false;
    std::ofstream out(to.c_str(), std::ios::binary | std::ios::trunc);
    if (!out) return false;
    char buffer[4096];
    while (in) {
        in.read(buffer, sizeof(buffer));
        const std::streamsize got = in.gcount();
        if (got > 0) out.write(buffer, got);
    }
    out.flush();
    return static_cast<bool>(out);
}

/// Moves a finished temp file over the real file.
bool replaceFile(const std::string& from, const std::string& to) {
#if defined(_WIN32)
    std::remove(to.c_str());  // on Windows rename() refuses to overwrite an existing file
#endif
    return std::rename(from.c_str(), to.c_str()) == 0;
}

/// Related-action menu shown at the bottom of a screen. Returns 1..n for a shortcut,
/// 0 for "back to the menu".
int chooseNext(const std::vector<std::string>& labels) {
    std::cout << "\n" << std::string(40, '-') << "\nWhat would you like to do next?\n";
    for (std::size_t i = 0; i < labels.size(); ++i) {
        std::cout << "  " << (i + 1) << ". " << labels[i] << "\n";
    }
    std::cout << "  0. Back to the menu\n";
    return readInt("Choose: ", 0, static_cast<int>(labels.size()));
}

/// Upper-case copy of a text (used to compare section names without caring about case).
std::string upperText(const std::string& text) {
    std::string out = text;
    for (std::size_t i = 0; i < out.size(); ++i) {
        out[i] = static_cast<char>(std::toupper(static_cast<unsigned char>(out[i])));
    }
    return out;
}

/// True for a section line such as  [admin]  or  [volunteer]  inside input.txt.
bool isSectionLine(const std::string& raw) {
    const std::string t = trim(raw);
    if (t.size() < 3 || t[0] != '[' || t[t.size() - 1] != ']') return false;
    for (std::size_t i = 1; i + 1 < t.size(); ++i) {
        if (!std::isalpha(static_cast<unsigned char>(t[i]))) return false;
    }
    return true;
}

/// INPUT FILE MODE. When the program is started as   program.exe < input.txt   one input.txt
/// can hold the answers of all three programs, each one in its own section:
///
///     [admin]       <- answers for volunteer_hub_admin
///     [volunteer]   <- answers for volunteer_portal
///     [industry]    <- answers for industry_portal
///
/// Only the lines of this program's section are used. A file without any [section] line is
/// used as it is. Nothing changes when the user types on the keyboard.
void useInputSection(const std::string& section) {
    if (stdinIsTerminal()) return;
    std::vector<std::string> lines;
    std::string line;
    while (std::getline(std::cin, line)) {
        if (!line.empty() && line[line.size() - 1] == '\r') line.erase(line.size() - 1);  // Windows file
        lines.push_back(line);
    }

    bool hasSections = false;
    for (std::size_t i = 0; i < lines.size(); ++i) {
        if (isSectionLine(lines[i])) hasSections = true;
    }

    std::vector<std::string> mine;
    bool inside = !hasSections;
    for (std::size_t i = 0; i < lines.size(); ++i) {
        if (hasSections && isSectionLine(lines[i])) {
            inside = (upperText(trim(lines[i])) == "[" + upperText(section) + "]");
            continue;
        }
        if (inside) mine.push_back(lines[i]);
    }
    while (!mine.empty() && trim(mine.back()).empty()) mine.pop_back();  // blank gap before next section

    static std::istringstream script;  // must stay alive for the whole run
    std::string text;
    for (std::size_t i = 0; i < mine.size(); ++i) text += mine[i] + "\n";
    script.clear();
    script.str(text);
    std::cin.clear();
    std::cin.rdbuf(script.rdbuf());
}

}  // namespace util

// =============================================================================
//  Domain model (same layout as the main application's data files)
// =============================================================================
enum class Role { Volunteer = 0, Organisation, Corporate, EventCoordinator, AreaTeamLeader, Admin };
enum class Verification { Pending = 0, Verified, Rejected };
enum class EventStatus { Open = 0, Closed, Completed, Removed };
enum class AppStatus { Pending = 0, Shortlisted, Accepted, Rejected };
enum class ReportTarget { User = 1, Event = 2 };

std::string roleName(Role r) {
    switch (r) {
        case Role::Volunteer:        return "Volunteer / Participant";
        case Role::Organisation:     return "Organisation";
        case Role::Corporate:        return "Corporate / Industry Participant";
        case Role::EventCoordinator: return "Event Coordinator";
        case Role::AreaTeamLeader:   return "Area Team Leader";
        case Role::Admin:            return "Administrator";
    }
    return "Unknown";
}

std::string verificationName(Verification v) {
    switch (v) {
        case Verification::Pending:  return "Pending";
        case Verification::Verified: return "Verified";
        case Verification::Rejected: return "Rejected";
    }
    return "Unknown";
}

std::string eventStatusName(EventStatus s) {
    switch (s) {
        case EventStatus::Open:      return "Open";
        case EventStatus::Closed:    return "Closed";
        case EventStatus::Completed: return "Completed";
        case EventStatus::Removed:   return "Removed";
    }
    return "Unknown";
}

/// Roles whose publishing rights depend on administrator verification (BR2).
bool needsVerification(Role r) { return r == Role::Organisation || r == Role::Corporate; }

struct User {
    int id = 0;
    std::string username;
    std::string passwordRecord;  // "salt:hash"
    std::string fullName;
    Role role = Role::Volunteer;
    std::string division, district, upazila;
    std::string skills, interests, availability;
    Verification verification = Verification::Verified;
    bool active = true;
    std::string document;  // registration / NID reference for verification
};

struct Event {
    int id = 0;
    int organiserId = 0;
    int coordinatorId = 0;
    std::string title, category;
    std::string division, district, upazila;
    std::string date;  // YYYY-MM-DD
    int durationHours = 1;
    std::string skills, eligibility;
    int capacity = 1;
    int sdg = 0;
    EventStatus status = EventStatus::Open;
    std::string tasks;
};

struct Application {
    int id = 0;
    int eventId = 0;
    int volunteerId = 0;
    AppStatus status = AppStatus::Pending;
    bool attended = false;
    double hours = 0.0;
    std::string appliedOn;
};

struct Certificate {
    int id = 0;
    int applicationId = 0;
    int volunteerId = 0;
    int eventId = 0;
    std::string code;
    std::string issuedOn;
    std::string badge;
    double hours = 0.0;
};

struct Report {
    int id = 0;
    int reporterId = 0;
    ReportTarget targetType = ReportTarget::User;
    int targetId = 0;
    std::string reason;
    bool resolved = false;
    std::string resolution;
    std::string createdOn;
};

struct Feedback {
    int id = 0;
    int eventId = 0;
    int userId = 0;
    int rating = 5;
    std::string comment;
};

struct Team {
    int id = 0;
    int leaderId = 0;
    std::string name;
    std::string division, district, upazila;
    std::vector<int> members;
};

struct Alert {
    int id = 0;
    int teamId = 0;
    int senderId = 0;
    std::string message;
    std::string sentOn;
};

struct AuditEntry {
    std::string timestamp;
    int userId;
    std::string action;
    AuditEntry() : userId(0) {}
    AuditEntry(const std::string& t, int u, const std::string& a) : timestamp(t), userId(u), action(a) {}
};

// =============================================================================
//  Volunteer Requests / Events  (NEW FEATURE)
//  Created by the Administrator, joined by Volunteers.
//  Stored in its own file  data/requests.txt  so the industry program (which does
//  not know these records) is never affected by them.
// =============================================================================
enum class RequestStatus { Open = 0, Filled, Closed };

std::string requestStatusName(RequestStatus s) {
    switch (s) {
        case RequestStatus::Open:   return "Open";
        case RequestStatus::Filled: return "Filled";
        case RequestStatus::Closed: return "Closed";
    }
    return "Unknown";
}

struct HelpRequest {
    int id = 0;
    std::string title;
    std::string category;
    std::string description;
    RequestStatus status = RequestStatus::Open;
    int volunteersNeeded = 1;
    int createdBy = 0;  // administrator id
    std::string createdOn;
};

/// One volunteer who joined one request (the "participant list").
struct RequestParticipant {
    int requestId = 0;
    int volunteerId = 0;
    std::string joinedOn;
};

// Names of the data files (all inside the data folder)
const char* const ADMIN_FILE = "admin.txt";
const char* const VOLUNTEER_FILE = "volunteer.txt";
const char* const INDUSTRY_FILE = "industry.txt";
const char* const REQUEST_FILE = "requests.txt";


// =============================================================================
//  DataStore : in-memory tables + flat-file persistence
// =============================================================================
class DataStore {
public:
    std::vector<User> users;
    std::vector<Event> events;
    std::vector<Application> applications;
    std::vector<Certificate> certificates;
    std::vector<Report> reports;
    std::vector<Feedback> feedback;
    std::vector<Team> teams;
    std::vector<Alert> alerts;
    std::vector<AuditEntry> audit;
    std::vector<std::string> categories;
    std::vector<HelpRequest> requests;              // NEW: admin-created requests/events
    std::vector<RequestParticipant> participants;   // NEW: who joined which request

    explicit DataStore(std::string directory) : dir_(std::move(directory)) {}

    const std::string& directory() const { return dir_; }
    std::size_t skippedRecords() const { return skipped_; }

    template <typename T>
    static int nextId(const std::vector<T>& rows) {
        int maxId = 0;
        for (const T& row : rows) maxId = std::max(maxId, row.id);
        return maxId + 1;
    }

    // -------------------------------------------------------------------------
    //  The three data files (each one is read with ifstream and written with ofstream)
    //     admin.txt     : administrator accounts, reports, audit log, categories
    //     volunteer.txt : volunteer / coordinator / team-leader accounts, their applications,
    //                     feedback, local teams and alerts
    //     industry.txt  : organisation + corporate accounts, events, their applications,
    //                     certificates, feedback
    //  Every line has the form   TAG|field|field|...   (TAG = USER, EVENT, APP, ...).
    //  All three programs read all three files and write each record back to the file
    //  that owns it, so the programs keep working on the same data.
    // -------------------------------------------------------------------------

    /// READ OPERATION : loads every table from the 3 files (missing file = empty).
    void load() {
        util::makeDirs(dir_);
        skipped_ = 0;
        for (const char* name : {ADMIN_FILE, VOLUNTEER_FILE, INDUSTRY_FILE, REQUEST_FILE})
            readFile(name);

        // Rows of one table may come from two files: restore the id order.
        std::sort(users.begin(), users.end(),
                  [](const User& a, const User& b) { return a.id < b.id; });
        std::sort(applications.begin(), applications.end(),
                  [](const Application& a, const Application& b) { return a.id < b.id; });
        std::sort(feedback.begin(), feedback.end(),
                  [](const Feedback& a, const Feedback& b) { return a.id < b.id; });
    }

    /// WRITE OPERATION : writes every table to the 3 files. Each file is written to a
    /// temp file with ofstream and then renamed, so a crash cannot leave a half-written file.
    void save() const {
        using util::join;
        using std::to_string;

        std::map<int, Role> roleOf;
        for (const User& u : users) roleOf[u.id] = u.role;
        auto industryUser = [&](int id) {
            const auto it = roleOf.find(id);
            return it != roleOf.end() && needsVerification(it->second);
        };

        std::vector<std::string> admin, volunteer, industry;

        for (const User& u : users) {
            const std::string row =
                join({"USER", to_string(u.id), u.username, u.passwordRecord, u.fullName,
                      to_string(static_cast<int>(u.role)), u.division, u.district, u.upazila,
                      u.skills, u.interests, u.availability,
                      to_string(static_cast<int>(u.verification)), u.active ? "1" : "0",
                      u.document});
            if (u.role == Role::Admin) admin.push_back(row);
            else if (needsVerification(u.role)) industry.push_back(row);
            else volunteer.push_back(row);
        }
        for (const Event& e : events) {
            industry.push_back(
                join({"EVENT", to_string(e.id), to_string(e.organiserId), to_string(e.coordinatorId),
                      e.title, e.category, e.division, e.district, e.upazila, e.date,
                      to_string(e.durationHours), e.skills, e.eligibility, to_string(e.capacity),
                      to_string(e.sdg), to_string(static_cast<int>(e.status)), e.tasks}));
        }
        for (const Application& a : applications) {
            const std::string row =
                join({"APP", to_string(a.id), to_string(a.eventId), to_string(a.volunteerId),
                      to_string(static_cast<int>(a.status)), a.attended ? "1" : "0",
                      to_string(a.hours), a.appliedOn});
            (industryUser(a.volunteerId) ? industry : volunteer).push_back(row);
        }
        for (const Certificate& c : certificates) {
            industry.push_back(
                join({"CERT", to_string(c.id), to_string(c.applicationId), to_string(c.volunteerId),
                      to_string(c.eventId), c.code, c.issuedOn, c.badge, to_string(c.hours)}));
        }
        for (const Report& r : reports) {
            admin.push_back(join({"REPORT", to_string(r.id), to_string(r.reporterId),
                                  to_string(static_cast<int>(r.targetType)), to_string(r.targetId),
                                  r.reason, r.resolved ? "1" : "0", r.resolution, r.createdOn}));
        }
        for (const Feedback& f : feedback) {
            const std::string row = join({"FEEDBACK", to_string(f.id), to_string(f.eventId),
                                          to_string(f.userId), to_string(f.rating), f.comment});
            (industryUser(f.userId) ? industry : volunteer).push_back(row);
        }
        for (const Team& t : teams) {
            std::string members;
            for (std::size_t i = 0; i < t.members.size(); ++i) {
                if (i > 0) members += ',';
                members += to_string(t.members[i]);
            }
            volunteer.push_back(join({"TEAM", to_string(t.id), to_string(t.leaderId), t.name,
                                      t.division, t.district, t.upazila, members}));
        }
        for (const Alert& a : alerts) {
            volunteer.push_back(join({"ALERT", to_string(a.id), to_string(a.teamId),
                                      to_string(a.senderId), a.message, a.sentOn}));
        }
        for (const AuditEntry& e : audit) {
            admin.push_back(join({"AUDIT", e.timestamp, to_string(e.userId), e.action}));
        }
        for (const std::string& c : categories) admin.push_back(join({"CATEGORY", c}));

        // NEW: requests.txt  (REQUEST lines first, then PARTICIPANT lines)
        std::vector<std::string> requestLines;
        for (const HelpRequest& r : requests) {
            requestLines.push_back(join({"REQUEST", to_string(r.id), r.title, r.category, r.description,
                                         to_string(static_cast<int>(r.status)),
                                         to_string(r.volunteersNeeded), to_string(r.createdBy),
                                         r.createdOn}));
        }
        for (const RequestParticipant& p : participants) {
            requestLines.push_back(join({"PARTICIPANT", to_string(p.requestId),
                                         to_string(p.volunteerId), p.joinedOn}));
        }

        writeFile(ADMIN_FILE, admin);
        writeFile(VOLUNTEER_FILE, volunteer);
        writeFile(INDUSTRY_FILE, industry);
        writeFile(REQUEST_FILE, requestLines);
    }

private:
    std::string dir_;
    std::size_t skipped_ = 0;

    std::string path(const std::string& name) const { return util::joinPath(dir_, name); }

    /// ifstream : reads one data file line by line and sends each line to parseRow.
    void readFile(const std::string& name) {
        std::ifstream in(path(name).c_str());
        if (!in) return;  // first run: file does not exist yet
        std::string line;
        while (std::getline(in, line)) {
            if (util::trim(line).empty()) continue;
            const std::vector<std::string> parts = util::split(line, '|');
            const std::vector<std::string> fields(parts.begin() + 1, parts.end());
            try {
                if (!parseRow(parts[0], fields)) ++skipped_;
            } catch (const std::exception&) {
                ++skipped_;  // malformed numeric field: skip this record only
            }
        }
    }

    /// Turns one line (tag + fields) into a row of the matching table.
    bool parseRow(const std::string& tag, const std::vector<std::string>& f) {
        if (tag == "USER") {
            if (f.size() != 14) return false;
            User u;
            u.id = std::stoi(f[0]);
            u.username = f[1];
            u.passwordRecord = f[2];
            u.fullName = f[3];
            u.role = static_cast<Role>(std::stoi(f[4]));
            u.division = f[5];
            u.district = f[6];
            u.upazila = f[7];
            u.skills = f[8];
            u.interests = f[9];
            u.availability = f[10];
            u.verification = static_cast<Verification>(std::stoi(f[11]));
            u.active = (f[12] == "1");
            u.document = f[13];
            users.push_back(u);
        } else if (tag == "EVENT") {
            if (f.size() != 16) return false;
            Event e;
            e.id = std::stoi(f[0]);
            e.organiserId = std::stoi(f[1]);
            e.coordinatorId = std::stoi(f[2]);
            e.title = f[3];
            e.category = f[4];
            e.division = f[5];
            e.district = f[6];
            e.upazila = f[7];
            e.date = f[8];
            e.durationHours = std::stoi(f[9]);
            e.skills = f[10];
            e.eligibility = f[11];
            e.capacity = std::stoi(f[12]);
            e.sdg = std::stoi(f[13]);
            e.status = static_cast<EventStatus>(std::stoi(f[14]));
            e.tasks = f[15];
            events.push_back(e);
        } else if (tag == "APP") {
            if (f.size() != 7) return false;
            Application a;
            a.id = std::stoi(f[0]);
            a.eventId = std::stoi(f[1]);
            a.volunteerId = std::stoi(f[2]);
            a.status = static_cast<AppStatus>(std::stoi(f[3]));
            a.attended = (f[4] == "1");
            a.hours = std::stod(f[5]);
            a.appliedOn = f[6];
            applications.push_back(a);
        } else if (tag == "CERT") {
            if (f.size() != 8) return false;
            Certificate c;
            c.id = std::stoi(f[0]);
            c.applicationId = std::stoi(f[1]);
            c.volunteerId = std::stoi(f[2]);
            c.eventId = std::stoi(f[3]);
            c.code = f[4];
            c.issuedOn = f[5];
            c.badge = f[6];
            c.hours = std::stod(f[7]);
            certificates.push_back(c);
        } else if (tag == "REPORT") {
            if (f.size() != 8) return false;
            Report r;
            r.id = std::stoi(f[0]);
            r.reporterId = std::stoi(f[1]);
            r.targetType = static_cast<ReportTarget>(std::stoi(f[2]));
            r.targetId = std::stoi(f[3]);
            r.reason = f[4];
            r.resolved = (f[5] == "1");
            r.resolution = f[6];
            r.createdOn = f[7];
            reports.push_back(r);
        } else if (tag == "FEEDBACK") {
            if (f.size() != 5) return false;
            Feedback fb;
            fb.id = std::stoi(f[0]);
            fb.eventId = std::stoi(f[1]);
            fb.userId = std::stoi(f[2]);
            fb.rating = std::stoi(f[3]);
            fb.comment = f[4];
            feedback.push_back(fb);
        } else if (tag == "TEAM") {
            if (f.size() != 7) return false;
            Team t;
            t.id = std::stoi(f[0]);
            t.leaderId = std::stoi(f[1]);
            t.name = f[2];
            t.division = f[3];
            t.district = f[4];
            t.upazila = f[5];
            for (const std::string& m : util::split(f[6], ',')) {
                if (!m.empty()) t.members.push_back(std::stoi(m));
            }
            teams.push_back(t);
        } else if (tag == "ALERT") {
            if (f.size() != 5) return false;
            Alert a;
            a.id = std::stoi(f[0]);
            a.teamId = std::stoi(f[1]);
            a.senderId = std::stoi(f[2]);
            a.message = f[3];
            a.sentOn = f[4];
            alerts.push_back(a);
        } else if (tag == "AUDIT") {
            if (f.size() != 3) return false;
            audit.push_back({f[0], std::stoi(f[1]), f[2]});
        } else if (tag == "CATEGORY") {
            if (f.size() != 1) return false;
            if (!f[0].empty()) categories.push_back(f[0]);
        } else if (tag == "REQUEST") {
            if (f.size() != 8) return false;
            HelpRequest r;
            r.id = std::stoi(f[0]);
            r.title = f[1];
            r.category = f[2];
            r.description = f[3];
            r.status = static_cast<RequestStatus>(std::stoi(f[4]));
            r.volunteersNeeded = std::stoi(f[5]);
            r.createdBy = std::stoi(f[6]);
            r.createdOn = f[7];
            requests.push_back(r);
        } else if (tag == "PARTICIPANT") {
            if (f.size() != 3) return false;
            RequestParticipant p;
            p.requestId = std::stoi(f[0]);
            p.volunteerId = std::stoi(f[1]);
            p.joinedOn = f[2];
            participants.push_back(p);
        } else {
            return false;  // unknown tag
        }
        return true;
    }

    /// ofstream : writes all lines of one data file (temp file + rename).
    void writeFile(const std::string& name, const std::vector<std::string>& lines) const {
        const std::string target = path(name);
        const std::string temp = path(name + ".tmp");
        {
            std::ofstream out(temp.c_str(), std::ios::trunc);
            if (!out) throw std::runtime_error("Cannot write file: " + temp);
            for (const std::string& line : lines) out << line << '\n';
            out.flush();
            if (!out) throw std::runtime_error("Write failed: " + temp);
        }
        if (!util::replaceFile(temp, target)) throw std::runtime_error("Cannot replace " + target);
    }
};

// =============================================================================
//  AdminModule : everything the Administrator can do
// =============================================================================
class AdminModule {
public:
    explicit AdminModule(const std::string& dataDir) : store_(dataDir) {}

    /// Entry point: loads data, seeds defaults, authenticates, then shows the admin menu.
    void run() {
        bool notice = false;
        store_.load();
        seedDefaults();
        if (store_.skippedRecords() > 0) {
            notice = true;
            std::cout << "Warning: " << store_.skippedRecords()
                      << " malformed data record(s) were skipped while loading.\n";
        }

        if (notice) util::pause();  // let the user read start-up messages
        util::clearScreen();
        util::printHeader("BANGLADESH VOLUNTEER HUB - ADMINISTRATOR CONSOLE");
        if (!login()) return;
        while (adminId_ != 0) runAdminMenu();
    }

private:
    DataStore store_;
    int adminId_ = 0;  // id of the logged-in administrator (0 = nobody)

    // -------------------------------------------------------------------------
    //  Infrastructure helpers
    // -------------------------------------------------------------------------

    /// Creates the default administrator and categories on first run.
    void seedDefaults() {
        bool changed = false;
        if (store_.categories.empty()) {
            store_.categories = {"Disaster", "Blood", "Education", "Environment", "Health",
                                 "Community"};
            changed = true;
        }
        const bool hasAdmin = std::any_of(store_.users.begin(), store_.users.end(),
                                          [](const User& u) { return u.role == Role::Admin; });
        if (!hasAdmin) {
            User admin;
            admin.id = DataStore::nextId(store_.users);
            admin.username = "admin";
            admin.passwordRecord = util::createPasswordRecord("Admin@123");
            admin.fullName = "System Administrator";
            admin.role = Role::Admin;
            admin.verification = Verification::Verified;
            store_.users.push_back(admin);
            changed = true;
        }
        if (changed) persist();
    }

    /// Saves all data; reports (but survives) I/O failures.
    void persist() {
        try {
            store_.save();
        } catch (const std::exception& ex) {
            std::cout << "  [Error] Could not save data: " << ex.what() << "\n";
        }
    }

    /// Records an action in the audit trail and saves everything.
    void logAction(const std::string& action) {
        store_.audit.push_back({util::nowStamp(), adminId_, util::sanitize(action)});
        persist();
    }

    // Lookup helpers. Pointers are valid only until the next push_back/erase.
    User* findUser(int id) {
        for (User& u : store_.users) if (u.id == id) return &u;
        return nullptr;
    }
    User* findUserByName(const std::string& username) {
        const std::string key = util::toLower(username);
        for (User& u : store_.users) if (util::toLower(u.username) == key) return &u;
        return nullptr;
    }
    Event* findEvent(int id) {
        for (Event& e : store_.events) if (e.id == id) return &e;
        return nullptr;
    }
    User& me() {
        User* u = findUser(adminId_);
        if (!u) throw std::logic_error("No administrator is logged in.");
        return *u;
    }

    std::string userName(int id) {
        const User* u = findUser(id);
        return u ? u->fullName : "(unknown)";
    }

    static std::string locationText(const std::string& division, const std::string& district,
                                    const std::string& upazila) {
        std::string text;
        for (const std::string& part : {upazila, district, division}) {
            if (part.empty()) continue;
            if (!text.empty()) text += ", ";
            text += part;
        }
        return text.empty() ? "Not set" : text;
    }

    int acceptedCount(int eventId) const {
        int count = 0;
        for (const Application& a : store_.applications) {
            if (a.eventId == eventId && a.status == AppStatus::Accepted) ++count;
        }
        return count;
    }

    void printEvent(const Event& e) {
        std::cout << "[" << e.id << "] " << e.title << "  (" << e.category << ")\n"
                  << "     Where   : " << locationText(e.division, e.district, e.upazila) << "\n"
                  << "     When    : " << e.date << " | " << e.durationHours << " hour(s)\n"
                  << "     Seats   : " << acceptedCount(e.id) << "/" << e.capacity
                  << " filled | Status: " << eventStatusName(e.status) << "\n"
                  << "     Host    : " << userName(e.organiserId) << "\n";
    }

    // -------------------------------------------------------------------------
    //  FR2 / FR3 : Administrator authentication
    // -------------------------------------------------------------------------

    /// Only active accounts with the Administrator role are accepted (3 attempts).
    bool login() {
        util::printHeader("Administrator Login");
        for (int attempt = 1; attempt <= 3; ++attempt) {
            const std::string username = util::readLine("Username: ");
            const std::string password = util::readPassword("Password: ");
            User* user = findUserByName(username);
            if (user && user->role == Role::Admin && user->active &&
                util::verifyPassword(password, user->passwordRecord)) {
                adminId_ = user->id;
                logAction("Admin login");
                std::cout << "\nWelcome, " << user->fullName << " (" << roleName(user->role)
                          << ")!\n";
                return true;
            }
            std::cout << "  Invalid credentials, inactive account or not an administrator. "
                         "Attempt " << attempt << " of 3.\n";
        }
        std::cout << "Too many failed attempts. Exiting.\n";
        return false;
    }

    void logout() {
        logAction("Admin logout");
        adminId_ = 0;
        std::cout << "You have been logged out. Goodbye!\n";
    }

    void changePassword() {
        const std::string current = util::readPassword("Current password: ");
        if (!util::verifyPassword(current, me().passwordRecord)) {
            std::cout << "  Incorrect current password.\n";
            return;
        }
        const std::string fresh = util::readPassword("New password (min 6 chars, letters + digits): ");
        if (!util::strongPassword(fresh)) {
            std::cout << "  Weak password. Password not changed.\n";
            return;
        }
        if (util::readPassword("Confirm new password: ") != fresh) {
            std::cout << "  Passwords do not match. Password not changed.\n";
            return;
        }
        me().passwordRecord = util::createPasswordRecord(fresh);
        logAction("Changed own password");
        std::cout << "Password updated.\n";
    }

    // -------------------------------------------------------------------------
    //  Administrator menu
    // -------------------------------------------------------------------------

    enum class Page {
        None = 0, Dashboard = 1, VerifyOrganisations = 2, ModerateReports = 3, ManageUsers = 4,
        ManageCategories = 5, RemoveEvent = 6, ImpactReport = 7, AuditLog = 8,
        IntegrityCheck = 9, Backup = 10, ChangePassword = 11, Requests = 12
    };

    // -------------------------------------------------------------------------
    //  Connected navigation
    //  Every screen ends with a "What would you like to do next?" list of the related
    //  screens. Choosing one opens it directly on a clean screen; 0 goes back to the menu.
    //  runPage() is a plain loop (no screen calls another screen), so the call stack never
    //  grows and 0 always returns to the menu that opened it.
    // -------------------------------------------------------------------------
    struct Shortcut {
        std::string label;
        Page page;
    };

    void runPage(Page page) {
        while (page != Page::None) {
            util::clearScreen();
            showPage(page);
            const std::vector<Shortcut> next = shortcutsFor(page);
            if (next.empty()) return;  // the screen is its own menu loop (0 already went back)
            std::vector<std::string> labels;
            for (const Shortcut& s : next) labels.push_back(s.label);
            const int pick = util::chooseNext(labels);
            page = (pick == 0) ? Page::None : next[static_cast<std::size_t>(pick - 1)].page;
        }
    }

    void showPage(Page page) {
        switch (page) {
            case Page::Dashboard: showDashboard(); break;
            case Page::VerifyOrganisations: verifyOrganisations(); break;
            case Page::ModerateReports: moderateReports(); break;
            case Page::ManageUsers: manageUsers(); break;
            case Page::ManageCategories: manageCategories(); break;
            case Page::RemoveEvent: removeEvent(); break;
            case Page::ImpactReport: showImpactReport(); break;
            case Page::AuditLog: showAuditLog(); break;
            case Page::IntegrityCheck: checkIntegrity(); break;
            case Page::Backup: backupData(); break;
            case Page::ChangePassword: changePassword(); break;
            case Page::Requests: manageRequests(); break;
            case Page::None: break;
        }
    }

    /// The related screens offered after each screen.
    std::vector<Shortcut> shortcutsFor(Page page) {
        const Shortcut dashboard{"Back to the dashboard", Page::Dashboard};
        const Shortcut requests{"Volunteer requests / events", Page::Requests};
        switch (page) {
            case Page::Dashboard: {
                int pending = 0, openReports = 0, openRequests = 0;
                for (const HelpRequest& r : store_.requests) if (r.status == RequestStatus::Open) ++openRequests;
                for (const User& x : store_.users) {
                    if (needsVerification(x.role) && x.verification == Verification::Pending) ++pending;
                }
                for (const Report& r : store_.reports) if (!r.resolved) ++openReports;
                return {{"Verify organisations (" + std::to_string(pending) + " awaiting review)",
                         Page::VerifyOrganisations},
                        {"Moderate reports (" + std::to_string(openReports) + " open)",
                         Page::ModerateReports},
                        {"Manage users", Page::ManageUsers},
                        {"Volunteer requests / events (" + std::to_string(openRequests) + " open)",
                         Page::Requests},
                        {"Generate impact report", Page::ImpactReport},
                        {"View audit log", Page::AuditLog}};
            }
            case Page::VerifyOrganisations:
                return {{"Review more accounts", Page::VerifyOrganisations},
                        {"Manage users", Page::ManageUsers}, dashboard};
            case Page::ModerateReports:
                return {{"Manage users (act on a reported account)", Page::ManageUsers},
                        {"Remove an event", Page::RemoveEvent}, dashboard};
            case Page::ManageUsers:
                return {{"Verify organisations", Page::VerifyOrganisations},
                        {"Moderate reports", Page::ModerateReports},
                        {"View audit log", Page::AuditLog}};
            case Page::ManageCategories:
                return {{"Generate impact report", Page::ImpactReport}, dashboard};
            case Page::RemoveEvent:
                return {{"Moderate reports", Page::ModerateReports},
                        {"Generate impact report", Page::ImpactReport}, dashboard};
            case Page::ImpactReport:
                return {{"View audit log", Page::AuditLog}, requests, dashboard};
            case Page::Requests:
                return {};  // manageRequests() is its own menu loop
            case Page::AuditLog:
                return {{"Manage users", Page::ManageUsers}, dashboard};
            case Page::IntegrityCheck:
                return {{"Backup data files", Page::Backup}, {"View audit log", Page::AuditLog}};
            case Page::Backup:
                return {{"Data integrity check", Page::IntegrityCheck}, dashboard};
            case Page::ChangePassword:
                return {dashboard};
            case Page::None: break;
        }
        return {};
    }

    void runAdminMenu() {
        util::clearScreen();
        std::cout << "Logged in as: " << me().fullName << " (" << roleName(me().role) << ")\n";
        std::cout << "\nADMINISTRATOR MENU\n"
                     "  1. Dashboard\n"
                     "  2. Verify organisations\n"
                     "  3. Moderate reports\n"
                     "  4. Manage users\n"
                     "  5. Manage categories\n"
                     "  6. Remove an event\n"
                     "  7. Generate impact report\n"
                     "  8. View audit log\n"
                     "  9. Data integrity check\n"
                     " 10. Backup data files\n"
                     " 11. Change password\n"
                     " 12. Volunteer requests / events (create & manage)\n"
                     "  0. Logout\n";
        const int choice = util::readInt("Choose: ", 0, 12);
        if (choice == 0) {
            logout();
            return;
        }
        runPage(static_cast<Page>(choice));  // menu numbers 1..N match the Page values
    }


    // -------------------------------------------------------------------------
    //  FR14 : Administrator dashboard
    // -------------------------------------------------------------------------

    void showDashboard() {
        util::printHeader("Dashboard");
        const User& u = me();
        std::cout << u.fullName << " - " << roleName(u.role) << "\n" << std::string(40, '-') << "\n";

        int pending = 0, openReports = 0, active = 0;
        for (const User& x : store_.users) {
            if (needsVerification(x.role) && x.verification == Verification::Pending) ++pending;
            if (x.active) ++active;
        }
        for (const Report& r : store_.reports) if (!r.resolved) ++openReports;

        std::cout << "Active users              : " << active
                  << "\nAccounts awaiting review  : " << pending
                  << "\nOpen reports              : " << openReports << "\n";
    }

    // -------------------------------------------------------------------------
    //  FR5 / A-R1 : Organisation verification & credential approval
    // -------------------------------------------------------------------------

    void verifyOrganisations() {
        util::printHeader("Organisation Verification");
        bool any = false;
        for (const User& u : store_.users) {
            if (!needsVerification(u.role) || u.verification != Verification::Pending) continue;
            any = true;
            std::cout << "[" << u.id << "] " << u.fullName << " (" << roleName(u.role) << ")\n"
                      << "     Credential : " << u.document << "\n"
                      << "     Location   : " << locationText(u.division, u.district, u.upazila)
                      << "\n";
        }
        if (!any) {
            std::cout << "No accounts are waiting for verification.\n";
            return;
        }
        const int id = util::readInt("Enter account id to review (0 = back): ", 0, 1000000);
        if (id == 0) return;
        User* u = findUser(id);
        if (!u || !needsVerification(u->role) || u->verification != Verification::Pending) {
            std::cout << "  That account is not awaiting verification.\n";
            return;
        }
        std::cout << "  1. Approve\n  2. Reject\n  0. Cancel\n";
        const int decision = util::readInt("Decision: ", 0, 2);
        if (decision == 1) {
            u->verification = Verification::Verified;
            logAction("Verified account " + u->username);
            std::cout << "Account verified. Publishing privileges granted.\n";
        } else if (decision == 2) {
            u->verification = Verification::Rejected;
            logAction("Rejected account " + u->username);
            std::cout << "Account rejected.\n";
        }
    }

    // -------------------------------------------------------------------------
    //  FR16 / A-R2 : Content moderation & scam reporting
    // -------------------------------------------------------------------------

    void moderateReports() {
        while (true) {
            util::printHeader("Moderate Reports");
            std::vector<int> open;
            for (const Report& r : store_.reports) {
                if (r.resolved) continue;
                open.push_back(r.id);
                std::cout << "[" << r.id << "] " << r.createdOn << " | "
                          << (r.targetType == ReportTarget::User ? "User" : "Event") << " #"
                          << r.targetId << " | by " << userName(r.reporterId) << "\n     Reason: "
                          << r.reason << "\n";
            }
            if (open.empty()) {
                std::cout << "There are no open reports.\n";
                return;
            }
            const int id = util::readInt("Report id (0 = back): ", 0, 1000000);
            if (id == 0) return;
            if (std::find(open.begin(), open.end(), id) == open.end()) {
                std::cout << "  Choose an id from the list.\n";
                continue;
            }
            Report* report = nullptr;
            for (Report& r : store_.reports) if (r.id == id) report = &r;
            if (!report) continue;

            std::cout << "  1. Dismiss report\n  2. Remove / deactivate the target\n  0. Cancel\n";
            const int action = util::readInt("Action: ", 0, 2);
            if (action == 1) {
                report->resolved = true;
                report->resolution = "Dismissed";
            } else if (action == 2) {
                if (report->targetType == ReportTarget::User) {
                    User* target = findUser(report->targetId);
                    if (target && target->role == Role::Admin) {
                        std::cout << "  Administrators cannot be deactivated through reports.\n";
                        continue;
                    }
                    if (target) target->active = false;
                    report->resolution = "User deactivated";
                } else {
                    Event* target = findEvent(report->targetId);
                    if (target) target->status = EventStatus::Removed;
                    report->resolution = "Event removed";
                }
                report->resolved = true;
            } else {
                continue;
            }
            logAction("Resolved report #" + std::to_string(id) + ": " + report->resolution);
            std::cout << "Report resolved.\n";
        }
    }

    // -------------------------------------------------------------------------
    //  FR16 : User management
    // -------------------------------------------------------------------------

    void manageUsers() {
        while (true) {
            util::printHeader("Manage Users");
            for (const User& u : store_.users) {
                std::cout << "[" << u.id << "] " << u.username << " | " << roleName(u.role) << " | "
                          << (u.active ? "Active" : "Deactivated");
                if (needsVerification(u.role)) std::cout << " | " << verificationName(u.verification);
                std::cout << "\n";
            }
            std::cout << "  1. Activate / deactivate a user\n"
                         "  2. Change a user's role (Volunteer / Event Coordinator / Area Team Leader)\n"
                         "  3. Reset a user's password\n"
                         "  0. Back\n";
            const int choice = util::readInt("Choose: ", 0, 3);
            if (choice == 0) return;

            User* target = findUser(util::readInt("User id: ", 1, 1000000));
            if (!target) {
                std::cout << "  No such user.\n";
                continue;
            }
            if (target->role == Role::Admin) {
                std::cout << "  Administrator accounts cannot be modified here.\n";
                continue;
            }
            if (choice == 1) {
                target->active = !target->active;
                logAction(std::string(target->active ? "Activated " : "Deactivated ") +
                          target->username);
                std::cout << "User is now " << (target->active ? "active" : "deactivated") << ".\n";
            } else if (choice == 2) {
                if (needsVerification(target->role)) {
                    std::cout << "  Organisation and corporate accounts keep their role.\n";
                    continue;
                }
                std::cout << "  1. Volunteer\n  2. Event Coordinator\n  3. Area Team Leader\n";
                const int r = util::readInt("New role: ", 1, 3);
                target->role = (r == 1) ? Role::Volunteer
                                        : (r == 2 ? Role::EventCoordinator : Role::AreaTeamLeader);
                logAction("Changed role of " + target->username + " to " + roleName(target->role));
                std::cout << "Role updated.\n";
            } else {
                const std::string temp =
                    util::readPassword("Temporary password (min 6 chars, letters + digits): ");
                if (!util::strongPassword(temp)) {
                    std::cout << "  Weak password. Nothing was changed.\n";
                    continue;
                }
                target->passwordRecord = util::createPasswordRecord(temp);
                logAction("Reset password of " + target->username);
                std::cout << "Password reset. Ask the user to change it after logging in.\n";
            }
        }
    }

    // -------------------------------------------------------------------------
    //  FR16 : Category management
    // -------------------------------------------------------------------------

    void manageCategories() {
        while (true) {
            util::printHeader("Manage Categories");
            for (const std::string& c : store_.categories) std::cout << "  - " << c << "\n";
            std::cout << "  1. Add category\n  2. Remove category\n  0. Back\n";
            const int choice = util::readInt("Choose: ", 0, 2);
            if (choice == 0) return;
            const std::string name = util::readRequired("Category name: ");
            auto it = std::find_if(store_.categories.begin(), store_.categories.end(),
                                   [&](const std::string& c) {
                                       return util::toLower(c) == util::toLower(name);
                                   });
            if (choice == 1) {
                if (it != store_.categories.end()) {
                    std::cout << "  That category already exists.\n";
                    continue;
                }
                store_.categories.push_back(name);
                logAction("Added category " + name);
            } else {
                if (it == store_.categories.end()) {
                    std::cout << "  No such category.\n";
                    continue;
                }
                const bool inUse = std::any_of(store_.events.begin(), store_.events.end(),
                                               [&](const Event& e) { return e.category == *it; });
                if (inUse) {
                    std::cout << "  Category is used by existing events and cannot be removed.\n";
                    continue;
                }
                logAction("Removed category " + *it);
                store_.categories.erase(it);
                persist();
            }
        }
    }

    // -------------------------------------------------------------------------
    //  FR16 : Remove an opportunity (scam / inappropriate content)
    // -------------------------------------------------------------------------

    void removeEvent() {
        const int id = util::readInt("Event id to remove (0 = back): ", 0, 1000000);
        if (id == 0) return;
        Event* e = findEvent(id);
        if (!e || e->status == EventStatus::Removed) {
            std::cout << "  No such active event.\n";
            return;
        }
        printEvent(*e);
        if (!util::confirm("Remove this event?")) return;
        e->status = EventStatus::Removed;
        logAction("Removed event #" + std::to_string(id));
        std::cout << "Event removed.\n";
    }

    // -------------------------------------------------------------------------
    //  FR16 / A-R3 : Impact report and audit log
    // -------------------------------------------------------------------------

    /// Aggregated platform statistics, printed and saved to impact_report.txt.
    void showImpactReport() {
        int volunteers = 0, organisations = 0, verifiedOrgs = 0, others = 0;
        for (const User& u : store_.users) {
            if (u.role == Role::Volunteer || u.role == Role::Corporate) ++volunteers;
            else if (u.role == Role::Organisation) ++organisations;
            else ++others;
            if (needsVerification(u.role) && u.verification == Verification::Verified) ++verifiedOrgs;
        }
        int open = 0, completed = 0;
        for (const Event& e : store_.events) {
            if (e.status == EventStatus::Open) ++open;
            if (e.status == EventStatus::Completed) ++completed;
        }
        double hours = 0.0;
        for (const Application& a : store_.applications) {
            if (!a.attended) continue;
            const Event* e = findEvent(a.eventId);
            if (e && e->status == EventStatus::Completed) hours += a.hours;
        }

        std::ostringstream os;
        os << "BANGLADESH VOLUNTEER HUB - IMPACT REPORT (" << util::today() << ")\n"
           << std::string(52, '-') << "\n"
           << "Total volunteers / participants : " << volunteers << "\n"
           << "Registered organisations        : " << organisations << "\n"
           << "Verified organisations/corporate: " << verifiedOrgs << "\n"
           << "Coordinators, leaders, admins   : " << others << "\n"
           << "Active events                   : " << open << "\n"
           << "Completed events                : " << completed << "\n"
           << "Applications received           : " << store_.applications.size() << "\n"
           << "Certificates issued             : " << store_.certificates.size() << "\n"
           << "Verified service hours          : " << util::formatHours(hours) << "\n"
           << "Events by category:\n";
        for (const std::string& category : store_.categories) {
            int count = 0;
            for (const Event& e : store_.events) {
                if (e.category == category && e.status != EventStatus::Removed) ++count;
            }
            os << "   - " << category << ": " << count << "\n";
        }

        util::printHeader("Impact Report");
        std::cout << os.str();
        const std::string file = util::joinPath(store_.directory(), "impact_report.txt");
        std::ofstream out(file.c_str(), std::ios::trunc);
        if (out) {
            out << os.str();
            std::cout << "Report saved to " << file << "\n";
        }
        logAction("Generated impact report");
    }

    void showAuditLog() {
        util::printHeader("Audit Log (latest 50 entries)");
        if (store_.audit.empty()) {
            std::cout << "The audit log is empty.\n";
            return;
        }
        const std::size_t total = store_.audit.size();
        const std::size_t start = total > 50 ? total - 50 : 0;
        for (std::size_t i = start; i < total; ++i) {
            const AuditEntry& e = store_.audit[i];
            std::cout << e.timestamp << " | user " << e.userId << " | " << e.action << "\n";
        }
    }

    // -------------------------------------------------------------------------
    //  NFR4 : Database administration tools (integrity check and backup)
    // -------------------------------------------------------------------------

    /// Read-only consistency check of every table; reports problems, changes nothing.
    void checkIntegrity() {
        util::printHeader("Data Integrity Check");
        int problems = 0;
        auto problem = [&](const std::string& text) {
            ++problems;
            std::cout << "  [!] " << text << "\n";
        };

        std::set<int> userIds, eventIds, applicationIds;
        std::set<std::string> usernames, certificateCodes;

        for (const User& u : store_.users) {
            if (!userIds.insert(u.id).second) problem("Duplicate user id " + std::to_string(u.id));
            if (!usernames.insert(util::toLower(u.username)).second)
                problem("Duplicate username '" + u.username + "'");
            if (u.passwordRecord.find(':') == std::string::npos)
                problem("User #" + std::to_string(u.id) + " has a malformed password record");
        }
        for (const Event& e : store_.events) {
            if (!eventIds.insert(e.id).second) problem("Duplicate event id " + std::to_string(e.id));
        }
        for (const Application& a : store_.applications) {
            applicationIds.insert(a.id);
        }

        for (const Event& e : store_.events) {
            const std::string tag = "Event #" + std::to_string(e.id);
            if (!userIds.count(e.organiserId)) problem(tag + " has a missing organiser");
            if (e.coordinatorId != 0 && !userIds.count(e.coordinatorId))
                problem(tag + " has a missing coordinator");
            if (std::find(store_.categories.begin(), store_.categories.end(), e.category) ==
                store_.categories.end())
                problem(tag + " uses unknown category '" + e.category + "'");
            if (acceptedCount(e.id) > e.capacity) problem(tag + " has more accepted volunteers than capacity");
        }
        for (const Application& a : store_.applications) {
            const std::string tag = "Application #" + std::to_string(a.id);
            if (!eventIds.count(a.eventId)) problem(tag + " refers to a missing event");
            if (!userIds.count(a.volunteerId)) problem(tag + " refers to a missing volunteer");
            if (a.attended && a.status != AppStatus::Accepted)
                problem(tag + " has attendance but is not accepted");
        }
        for (const Certificate& c : store_.certificates) {
            const std::string tag = "Certificate #" + std::to_string(c.id);
            if (!certificateCodes.insert(c.code).second) problem(tag + " has a duplicate code");
            if (!applicationIds.count(c.applicationId)) problem(tag + " refers to a missing application");
            if (!userIds.count(c.volunteerId)) problem(tag + " refers to a missing volunteer");
        }
        for (const Report& r : store_.reports) {
            const std::string tag = "Report #" + std::to_string(r.id);
            if (!userIds.count(r.reporterId)) problem(tag + " has a missing reporter");
            const bool exists = (r.targetType == ReportTarget::User) ? userIds.count(r.targetId) > 0
                                                                      : eventIds.count(r.targetId) > 0;
            if (!exists) problem(tag + " refers to a missing target");
        }
        for (const Team& t : store_.teams) {
            if (!userIds.count(t.leaderId))
                problem("Team #" + std::to_string(t.id) + " has a missing leader");
        }

        std::cout << "Records: " << store_.users.size() << " users, " << store_.events.size()
                  << " events, " << store_.applications.size() << " applications, "
                  << store_.certificates.size() << " certificates, " << store_.reports.size()
                  << " reports.\n";
        if (store_.skippedRecords() > 0)
            std::cout << "Malformed lines skipped on load: " << store_.skippedRecords() << "\n";
        std::cout << (problems == 0 ? "No integrity problems found.\n"
                                    : std::to_string(problems) + " problem(s) found.\n");
        logAction("Ran data integrity check (" + std::to_string(problems) + " problem(s))");
    }

    /// Copies every data file into data/backups/backup_YYYYMMDD_HHMMSS/.
    void backupData() {
        util::printHeader("Backup Data Files");
        persist();  // make sure the files on disk are current before copying
        const std::string folder = util::joinPath(util::joinPath(store_.directory(), "backups"),
                                                  "backup_" + util::fileStamp());
        if (!util::makeDirs(folder)) {
            std::cout << "  Could not create " << folder << "\n";
            return;
        }
        const char* const dataFiles[] = {ADMIN_FILE, VOLUNTEER_FILE, INDUSTRY_FILE, REQUEST_FILE};
        int copied = 0;
        for (const char* fileName : dataFiles) {
            const std::string from = util::joinPath(store_.directory(), fileName);
            if (!std::ifstream(from.c_str())) continue;  // that file does not exist yet
            if (util::copyFile(from, util::joinPath(folder, fileName))) {
                ++copied;
            } else {
                std::cout << "  Could not copy " << fileName << "\n";
            }
        }
        std::cout << copied << " file(s) backed up to " << folder << "\n";
        logAction("Backed up " + std::to_string(copied) + " data file(s)");
    }

    // -------------------------------------------------------------------------
    //  NEW FEATURE : Volunteer requests / events (Admin creates, volunteers join)
    // -------------------------------------------------------------------------

    HelpRequest* findRequest(int id) {
        for (HelpRequest& r : store_.requests) if (r.id == id) return &r;
        return nullptr;
    }

    int participantCount(int requestId) const {
        int count = 0;
        for (const RequestParticipant& p : store_.participants) {
            if (p.requestId == requestId) ++count;
        }
        return count;
    }

    void printRequest(const HelpRequest& r) {
        std::cout << "[" << r.id << "] " << r.title << "  (" << r.category << ")\n"
                  << "     Details    : " << r.description << "\n"
                  << "     Status     : " << requestStatusName(r.status)
                  << " | Volunteers: " << participantCount(r.id) << "/" << r.volunteersNeeded
                  << " | Created " << r.createdOn << "\n"
                  << "     Participants: ";
        bool first = true;
        for (const RequestParticipant& p : store_.participants) {
            if (p.requestId != r.id) continue;
            std::cout << (first ? "" : ", ") << userName(p.volunteerId);
            first = false;
        }
        std::cout << (first ? "none yet" : "") << "\n";
    }

    std::string chooseCategory() {
        if (store_.categories.empty()) return "General";
        for (std::size_t i = 0; i < store_.categories.size(); ++i) {
            std::cout << "  " << (i + 1) << ". " << store_.categories[i] << "\n";
        }
        const int choice =
            util::readInt("Category: ", 1, static_cast<int>(store_.categories.size()));
        return store_.categories[static_cast<std::size_t>(choice - 1)];
    }

    /// Sub-menu: list of all requests + create + close/reopen.
    void manageRequests() {
        while (true) {
            util::clearScreen();
            util::printHeader("Volunteer Requests & Events");
            if (store_.requests.empty()) std::cout << "No requests have been created yet.\n";
            for (const HelpRequest& r : store_.requests) printRequest(r);
            std::cout << "\n  1. Create a new request / event\n"
                         "  2. Close or reopen a request\n"
                         "  0. Back\n";
            const int choice = util::readInt("Choose: ", 0, 2);
            if (choice == 0) return;
            util::clearScreen();  // each option opens on a fresh screen
            if (choice == 1) createRequest();
            else toggleRequest();
            util::pause();  // read the result, then back to a fresh request list
        }
    }

    void createRequest() {
        util::printHeader("Create Volunteer Request / Event");
        HelpRequest r;
        r.title = util::readRequired("Title (e.g. Blood Donation Camp): ");
        std::cout << "Select a category:\n";
        r.category = chooseCategory();
        r.description = util::readRequired("Description: ");
        r.volunteersNeeded = util::readInt("Number of volunteers needed (1-1000): ", 1, 1000);
        r.status = RequestStatus::Open;
        r.createdBy = adminId_;
        r.createdOn = util::today();
        r.id = DataStore::nextId(store_.requests);
        store_.requests.push_back(r);
        logAction("Created request #" + std::to_string(r.id) + ": " + r.title);  // also saves
        std::cout << "\nRequest created (ID " << r.id << ") and is now Open for volunteers.\n";
    }

    void toggleRequest() {
        util::printHeader("Close / Reopen a Request");
        if (store_.requests.empty()) {
            std::cout << "There are no requests yet.\n";
            return;
        }
        for (const HelpRequest& r : store_.requests) printRequest(r);
        const int id = util::readInt("\nRequest ID (0 = back): ", 0, 1000000);
        if (id == 0) return;
        HelpRequest* r = findRequest(id);
        if (!r) {
            std::cout << "  No such request.\n";
            return;
        }
        if (r->status == RequestStatus::Closed) {
            r->status = (participantCount(id) >= r->volunteersNeeded) ? RequestStatus::Filled
                                                                      : RequestStatus::Open;
            logAction("Reopened request #" + std::to_string(id));
            std::cout << "Request reopened (status: " << requestStatusName(r->status) << ").\n";
        } else {
            r->status = RequestStatus::Closed;
            logAction("Closed request #" + std::to_string(id));
            std::cout << "Request closed. Volunteers can no longer join it.\n";
        }
    }

};

// =============================================================================
//  Program entry point
// =============================================================================
int main() {
    try {
        util::useInputSection("admin");  // reads input.txt sections when started with  < input.txt
        AdminModule admin("data");
        admin.run();
    } catch (const util::InputClosed&) {
        std::cout << "\nInput closed. All completed actions were already saved. Goodbye!\n";
    } catch (const std::exception& ex) {
        std::cerr << "Fatal error: " << ex.what() << "\n";
        return 1;
    }
    return 0;
}
