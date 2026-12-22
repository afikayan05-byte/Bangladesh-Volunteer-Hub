/*
 * =============================================================================
 *  Bangladesh Volunteer Hub  -  FILE 3 of 3 : INDUSTRY PORTAL  (C++17)
 *  Course : SE 133 - Software Development Capstone Project
 * =============================================================================
 *
 *  Build :  g++ -std=c++17 -O2 -Wall -Wextra -o industry_portal industry_portal.cpp
 *  Run   :  ./industry_portal
 *
 *  Who uses it : Organisations (NGOs, clubs, social entities) and Corporate /
 *                Industry participants (CSR teams, company-led programmes).
 *  Data        : '|' separated text files in ./data (admin.txt, volunteer.txt, industry.txt; same database as the
 *                admin and volunteer programs, so all three work together).
 *
 *  Demo login  : helping_bd / Pass@123   (verified NGO)
 *                techcorp   / Pass@123   (verified corporate / CSR account)
 *                new_hope   / Pass@123   (NGO still waiting for admin verification)
 *                Or choose "Register" to create your own account (it stays
 *                "Pending" until an administrator verifies it - requirement BR2).
 *
 *  Requirement coverage (SRS):
 *    FR1  Registration (org / corporate) ..... registerAccount
 *    FR2  Login / Logout ..................... login / logout
 *    FR3  Role-based access .................. Organisation + Corporate accounts only
 *    FR5  Organisation verification status ... shown on dashboard; publishing blocked
 *                                              until an administrator verifies the account
 *    FR6  Create opportunity / event ......... createEvent / assignCoordinator
 *    FR7  Search & filter (corporate staff) .. searchEvents
 *    FR8  Apply (corporate staff) ............ applyToEvent / showMyApplications
 *    FR9  Application management ............. manageApplications
 *    FR11 Event schedule management .......... updateSchedule
 *    FR12 Attendance & service hours ......... recordAttendance
 *    FR13 Certificate generation ............. completeEvent / makeCertificateCode
 *    FR14 Dashboard & history ................ showDashboard
 *    FR15 Feedback review & reporting ........ viewEventFeedback / reportContent
 *    CSR / impact report for sponsors ........ showProgrammeImpact (saved to a file)
 *    NEW  Training programmes & paid events .. trainingAndPaidMenu (data/extras.txt; volunteers see them
 *                                              in their portal: communities, training, paid events)
 *
 *  Security note: passwords use a per-user random salt and an iterated FNV-1a
 *  hash (custom algorithm, as required by the SRS).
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
#include <cstdlib>
#include <cctype>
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
#include <utility>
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

/// Removes leading and trailing whitespace.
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

std::string toUpper(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(),
                   [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
    return s;
}

/// Splits a string on a delimiter, keeping empty fields.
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

/// Joins fields with '|' to build one record line.
std::string join(const std::vector<std::string>& fields) {
    std::string line;
    for (std::size_t i = 0; i < fields.size(); ++i) {
        if (i > 0) line += '|';
        line += fields[i];
    }
    return line;
}

/// Turns "Cooking, First Aid ,teaching" into {"cooking","first aid","teaching"}.
std::vector<std::string> tokenize(const std::string& csv) {
    std::vector<std::string> tokens;
    for (const std::string& part : split(csv, ',')) {
        const std::string t = toLower(trim(part));
        if (!t.empty()) tokens.push_back(t);
    }
    return tokens;
}

bool containsIgnoreCase(const std::string& haystack, const std::string& needle) {
    return toLower(haystack).find(toLower(needle)) != std::string::npos;
}

std::string formatHours(double hours) {
    std::ostringstream os;
    os << std::fixed << std::setprecision(1) << hours;
    return os.str();
}

/// Current local date as YYYY-MM-DD.
std::string today() {
    const std::time_t t = std::time(nullptr);
    char buffer[16];
    std::strftime(buffer, sizeof(buffer), "%Y-%m-%d", std::localtime(&t));
    return buffer;
}

/// Current local date and time as YYYY-MM-DD HH:MM:SS.
std::string nowStamp() {
    const std::time_t t = std::time(nullptr);
    char buffer[32];
    std::strftime(buffer, sizeof(buffer), "%Y-%m-%d %H:%M:%S", std::localtime(&t));
    return buffer;
}

/// Validates a real calendar date written as YYYY-MM-DD (leap years included).
bool isValidDate(const std::string& s) {
    if (s.size() != 10 || s[4] != '-' || s[7] != '-') return false;
    for (std::size_t i = 0; i < s.size(); ++i) {
        if (i == 4 || i == 7) continue;
        if (!std::isdigit(static_cast<unsigned char>(s[i]))) return false;
    }
    const int year = std::stoi(s.substr(0, 4));
    const int month = std::stoi(s.substr(5, 2));
    const int day = std::stoi(s.substr(8, 2));
    if (year < 2000 || year > 2100 || month < 1 || month > 12 || day < 1) return false;
    static const int daysInMonth[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    int limit = daysInMonth[month - 1];
    const bool leap = (year % 4 == 0 && year % 100 != 0) || (year % 400 == 0);
    if (month == 2 && leap) limit = 29;
    return day <= limit;
}

// ----------------------------- Password hashing ------------------------------

std::string toHex(std::uint64_t value) {
    std::ostringstream os;
    os << std::hex << std::setw(16) << std::setfill('0') << value;
    return os.str();
}

/// Random 64-bit salt rendered as 16 hex characters.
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

// ------------------------------ Console input --------------------------------

/// Reads one sanitised line; throws InputClosed when input ends.
std::string readLine(const std::string& prompt) {
    std::cout << prompt;
    std::string line;
    if (!std::getline(std::cin, line)) throw InputClosed{};
    const std::string clean = sanitize(line);
    if (!stdinIsTerminal()) std::cout << clean << '\n';  // answers read from input.txt are shown
    return clean;
}

/// Reads a non-empty line.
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

/// Reads an integer in [lo, hi]; re-prompts until valid.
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

/// Like readInt but a blank line returns -1 (used for optional filters).
int readOptionalInt(const std::string& prompt, int lo, int hi) {
    while (true) {
        const std::string s = readLine(prompt);
        if (s.empty()) return -1;
        try {
            std::size_t pos = 0;
            const int value = std::stoi(s, &pos);
            if (pos == s.size() && value >= lo && value <= hi) return value;
        } catch (const std::exception&) {
        }
        std::cout << "  Enter a number between " << lo << " and " << hi << " or leave blank.\n";
    }
}

double readDouble(const std::string& prompt, double lo, double hi) {
    while (true) {
        const std::string s = readLine(prompt);
        try {
            std::size_t pos = 0;
            const double value = std::stod(s, &pos);
            if (pos == s.size() && value >= lo && value <= hi) return value;
        } catch (const std::exception&) {
        }
        std::cout << "  Please enter a number between " << lo << " and " << hi << ".\n";
    }
}

/// Reads a valid YYYY-MM-DD date.
std::string readDate(const std::string& prompt) {
    while (true) {
        const std::string s = readLine(prompt);
        if (isValidDate(s)) return s;
        std::cout << "  Invalid date. Use the format YYYY-MM-DD (e.g. 2026-12-25).\n";
    }
}

/// Like readDate but a blank line returns "".
std::string readOptionalDate(const std::string& prompt) {
    while (true) {
        const std::string s = readLine(prompt);
        if (s.empty() || isValidDate(s)) return s;
        std::cout << "  Invalid date. Use YYYY-MM-DD or leave blank.\n";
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
//  Domain model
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

std::string appStatusName(AppStatus s) {
    switch (s) {
        case AppStatus::Pending:     return "Pending";
        case AppStatus::Shortlisted: return "Shortlisted";
        case AppStatus::Accepted:    return "Accepted";
        case AppStatus::Rejected:    return "Rejected";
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
    int coordinatorId = 0;  // 0 = organiser manages the event personally
    std::string title, category;
    std::string division, district, upazila;
    std::string date;  // YYYY-MM-DD
    int durationHours = 1;
    std::string skills, eligibility;
    int capacity = 1;
    int sdg = 0;  // 0 = not aligned, otherwise SDG 1..17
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
    std::string code;  // unique verification identifier (QR payload)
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

const std::vector<std::string> kDivisions = {"Dhaka",  "Chattogram", "Rajshahi", "Khulna",
                                             "Barishal", "Sylhet",     "Rangpur",  "Mymensingh"};

// =============================================================================
//  NEW (data/extras.txt) : communities, training programmes, paid events
//  Kept in its own file so the older data files keep exactly the same format.
// =============================================================================
struct Community {
    int id = 0;
    std::string name;
    std::string type;  // "Interest" or "Area"
    std::string division, district, upazila;  // used by Area communities
    std::string description;
    int creatorId = 0;
    std::string createdOn;
};

struct CommunityMember {
    int communityId = 0;
    int userId = 0;
    std::string joinedOn;
};

struct CommunityPost {
    int id = 0;
    int communityId = 0;
    int userId = 0;
    std::string message;
    std::string postedOn;
};

/// A training programme offered by an organisation / corporate account.
struct Training {
    int id = 0;
    int organiserId = 0;
    std::string title, category, description, location, date;
    int durationHours = 1;
    int capacity = 1;
    bool open = true;  // enrolment open
};

struct TrainingEnrollment {
    int trainingId = 0;
    int volunteerId = 0;
    bool completed = false;  // set by the training organiser
    std::string enrolledOn;
};

/// Marks one existing event as a PAID event.
struct PaidEventInfo {
    int eventId = 0;
    int amount = 0;                 // BDT per volunteer
    bool trainingRequired = true;   // only volunteers with a completed training may apply
};

// Names of the data files (all inside the data folder)
const char* const ADMIN_FILE = "admin.txt";
const char* const VOLUNTEER_FILE = "volunteer.txt";
const char* const INDUSTRY_FILE = "industry.txt";
const char* const EXTRAS_FILE = "extras.txt";  // NEW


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
    std::vector<Community> communities;               // NEW
    std::vector<CommunityMember> communityMembers;    // NEW
    std::vector<CommunityPost> communityPosts;        // NEW
    std::vector<Training> trainings;                  // NEW
    std::vector<TrainingEnrollment> enrollments;      // NEW
    std::vector<PaidEventInfo> paidEvents;            // NEW

    explicit DataStore(std::string directory) : dir_(std::move(directory)) {}

    const std::string& directory() const { return dir_; }
    std::size_t skippedRecords() const { return skipped_; }

    /// Next unique id for any table whose rows expose an `id` member.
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
        for (const char* name : {ADMIN_FILE, VOLUNTEER_FILE, INDUSTRY_FILE, EXTRAS_FILE}) readFile(name);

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

        writeFile(ADMIN_FILE, admin);
        writeFile(VOLUNTEER_FILE, volunteer);
        writeFile(INDUSTRY_FILE, industry);

        // NEW: extras.txt (communities, training programmes, paid events)
        std::vector<std::string> extraLines;
        for (const Community& c : communities) {
            extraLines.push_back(join({"COMMUNITY", to_string(c.id), c.name, c.type, c.division,
                                       c.district, c.upazila, c.description,
                                       to_string(c.creatorId), c.createdOn}));
        }
        for (const CommunityMember& m : communityMembers) {
            extraLines.push_back(join({"COMMEMBER", to_string(m.communityId), to_string(m.userId),
                                       m.joinedOn}));
        }
        for (const CommunityPost& p : communityPosts) {
            extraLines.push_back(join({"COMPOST", to_string(p.id), to_string(p.communityId),
                                       to_string(p.userId), p.message, p.postedOn}));
        }
        for (const Training& t : trainings) {
            extraLines.push_back(join({"TRAINING", to_string(t.id), to_string(t.organiserId), t.title,
                                       t.category, t.description, t.location, t.date,
                                       to_string(t.durationHours), to_string(t.capacity),
                                       t.open ? "1" : "0"}));
        }
        for (const TrainingEnrollment& en : enrollments) {
            extraLines.push_back(join({"TRAINENROLL", to_string(en.trainingId),
                                       to_string(en.volunteerId), en.completed ? "1" : "0",
                                       en.enrolledOn}));
        }
        for (const PaidEventInfo& p : paidEvents) {
            extraLines.push_back(join({"PAIDEVENT", to_string(p.eventId), to_string(p.amount),
                                       p.trainingRequired ? "1" : "0"}));
        }
        writeFile(EXTRAS_FILE, extraLines);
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
        } else if (tag == "COMMUNITY") {
            if (f.size() != 9) return false;
            Community c;
            c.id = std::stoi(f[0]);
            c.name = f[1];
            c.type = f[2];
            c.division = f[3];
            c.district = f[4];
            c.upazila = f[5];
            c.description = f[6];
            c.creatorId = std::stoi(f[7]);
            c.createdOn = f[8];
            communities.push_back(c);
        } else if (tag == "COMMEMBER") {
            if (f.size() != 3) return false;
            CommunityMember m;
            m.communityId = std::stoi(f[0]);
            m.userId = std::stoi(f[1]);
            m.joinedOn = f[2];
            communityMembers.push_back(m);
        } else if (tag == "COMPOST") {
            if (f.size() != 5) return false;
            CommunityPost p;
            p.id = std::stoi(f[0]);
            p.communityId = std::stoi(f[1]);
            p.userId = std::stoi(f[2]);
            p.message = f[3];
            p.postedOn = f[4];
            communityPosts.push_back(p);
        } else if (tag == "TRAINING") {
            if (f.size() != 10) return false;
            Training t;
            t.id = std::stoi(f[0]);
            t.organiserId = std::stoi(f[1]);
            t.title = f[2];
            t.category = f[3];
            t.description = f[4];
            t.location = f[5];
            t.date = f[6];
            t.durationHours = std::stoi(f[7]);
            t.capacity = std::stoi(f[8]);
            t.open = (f[9] == "1");
            trainings.push_back(t);
        } else if (tag == "TRAINENROLL") {
            if (f.size() != 4) return false;
            TrainingEnrollment en;
            en.trainingId = std::stoi(f[0]);
            en.volunteerId = std::stoi(f[1]);
            en.completed = (f[2] == "1");
            en.enrolledOn = f[3];
            enrollments.push_back(en);
        } else if (tag == "PAIDEVENT") {
            if (f.size() != 3) return false;
            PaidEventInfo p;
            p.eventId = std::stoi(f[0]);
            p.amount = std::stoi(f[1]);
            p.trainingRequired = (f[2] == "1");
            paidEvents.push_back(p);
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
//  Demo data : created automatically the first time any of the programs runs on
//  an empty ./data folder, so every program has real records to work with.
//  All demo accounts use the password  Pass@123  (admin uses  Admin@123).
// =============================================================================

/// Date `days` from today (negative = past) as YYYY-MM-DD.
std::string dateOffset(int days) {
    std::time_t now = std::time(nullptr);
    std::tm local = *std::localtime(&now);
    local.tm_mday += days;
    local.tm_hour = 12;  // noon avoids daylight-saving edge cases
    std::mktime(&local);
    char buffer[16];
    std::strftime(buffer, sizeof(buffer), "%Y-%m-%d", &local);
    return buffer;
}

void seedDemoData(DataStore& s) {
    const std::string pw = util::createPasswordRecord("Pass@123");

    auto addUser = [&](const std::string& username, const std::string& name, Role role,
                       const std::string& division, const std::string& district,
                       const std::string& upazila, const std::string& skills,
                       const std::string& interests, const std::string& availability,
                       Verification verification, const std::string& document) {
        User u;
        u.id = DataStore::nextId(s.users);
        u.username = username;
        u.passwordRecord = pw;
        u.fullName = name;
        u.role = role;
        u.division = division;
        u.district = district;
        u.upazila = upazila;
        u.skills = skills;
        u.interests = interests;
        u.availability = availability;
        u.verification = verification;
        u.document = document;
        s.users.push_back(u);
        return u.id;
    };

    const int rahim = addUser("rahim_vol", "Rahim Uddin", Role::Volunteer, "Dhaka", "Dhaka", "Mirpur",
                              "first aid, driving", "Disaster, Health", "Weekends",
                              Verification::Verified, "");
    const int nusrat = addUser("nusrat_vol", "Nusrat Jahan", Role::Volunteer, "Dhaka", "Dhaka",
                               "Dhanmondi", "teaching, english", "Education", "Evenings",
                               Verification::Verified, "");
    const int tanvir = addUser("tanvir_vol", "Tanvir Hasan", Role::Volunteer, "Chattogram",
                               "Chattogram", "Pahartali", "cooking, logistics",
                               "Disaster, Community", "Weekends", Verification::Verified, "");
    const int helping = addUser("helping_bd", "Helping Hands Bangladesh", Role::Organisation, "Dhaka",
                                "Dhaka", "Savar", "", "", "", Verification::Verified,
                                "NGO-REG-2024-1187");
    addUser("new_hope", "New Hope Foundation", Role::Organisation, "Sylhet", "Sylhet", "Zindabazar",
            "", "", "", Verification::Pending, "NGO-REG-2026-0042");
    const int techcorp = addUser("techcorp", "TechCorp BD CSR Team", Role::Corporate, "Dhaka", "Dhaka",
                                 "Gulshan", "software, mentoring", "Education", "Weekdays after 5pm",
                                 Verification::Verified, "TIN-8841203");
    const int karim = addUser("coord_karim", "Karim Ahmed", Role::EventCoordinator, "Dhaka", "Dhaka",
                              "Savar", "logistics", "Disaster", "Weekends", Verification::Verified, "");
    const int sumi = addUser("leader_sumi", "Sumaiya Akter", Role::AreaTeamLeader, "Dhaka", "Dhaka",
                             "Mirpur", "first aid", "Community", "Anytime", Verification::Verified, "");

    auto addEvent = [&](int organiser, int coordinator, const std::string& title,
                        const std::string& category, const std::string& division,
                        const std::string& district, const std::string& upazila, int dayOffset,
                        int duration, const std::string& skills, const std::string& eligibility,
                        int capacity, int sdg, EventStatus status, const std::string& tasks) {
        Event e;
        e.id = DataStore::nextId(s.events);
        e.organiserId = organiser;
        e.coordinatorId = coordinator;
        e.title = title;
        e.category = category;
        e.division = division;
        e.district = district;
        e.upazila = upazila;
        e.date = dateOffset(dayOffset);
        e.durationHours = duration;
        e.skills = skills;
        e.eligibility = eligibility;
        e.capacity = capacity;
        e.sdg = sdg;
        e.status = status;
        e.tasks = tasks;
        s.events.push_back(e);
        return e.id;
    };

    const int flood = addEvent(helping, karim, "Flood Relief Packing Drive", "Disaster", "Dhaka", "Dhaka",
                               "Savar", 7, 6, "logistics, cooking", "Age 18+", 30, 1,
                               EventStatus::Open, "Pack and load relief boxes");
    const int blood = addEvent(helping, 0, "Blood Donation Camp", "Blood", "Dhaka", "Dhaka", "Mirpur",
                               14, 4, "first aid", "Healthy donors, age 18-60", 20, 3,
                               EventStatus::Open, "Registration desk and donor care");
    const int english = addEvent(techcorp, 0, "Free English Classes for Slum Children", "Education",
                                 "Dhaka", "Dhaka", "Dhanmondi", 3, 3, "teaching, english", "", 10, 4,
                                 EventStatus::Open, "Teach basic spoken English");
    addEvent(helping, 0, "Riverbank Cleanup", "Environment", "Chattogram", "Chattogram", "Pahartali",
             21, 5, "", "", 40, 14, EventStatus::Open, "Collect and sort plastic waste");
    const int health = addEvent(helping, karim, "Community Health Awareness Day", "Health", "Dhaka",
                                "Dhaka", "Savar", 0, 4, "first aid", "", 15, 3, EventStatus::Open,
                                "Hand out leaflets and run a first-aid stall");
    const int trees = addEvent(helping, karim, "Tree Plantation Drive", "Environment", "Dhaka", "Dhaka",
                               "Savar", -20, 5, "", "", 25, 15, EventStatus::Completed,
                               "Plant and water saplings");

    auto addApplication = [&](int eventId, int volunteerId, AppStatus status, bool attended,
                              double hours, int appliedDaysAgo) {
        Application a;
        a.id = DataStore::nextId(s.applications);
        a.eventId = eventId;
        a.volunteerId = volunteerId;
        a.status = status;
        a.attended = attended;
        a.hours = hours;
        a.appliedOn = dateOffset(-appliedDaysAgo);
        s.applications.push_back(a);
        return a.id;
    };

    addApplication(flood, tanvir, AppStatus::Pending, false, 0.0, 1);
    addApplication(flood, rahim, AppStatus::Shortlisted, false, 0.0, 2);
    addApplication(blood, rahim, AppStatus::Pending, false, 0.0, 1);
    addApplication(english, nusrat, AppStatus::Pending, false, 0.0, 1);
    addApplication(health, rahim, AppStatus::Accepted, false, 0.0, 5);
    addApplication(health, nusrat, AppStatus::Accepted, false, 0.0, 5);
    const int a1 = addApplication(trees, rahim, AppStatus::Accepted, true, 5.0, 30);
    const int a2 = addApplication(trees, nusrat, AppStatus::Accepted, true, 4.0, 30);

    const std::string year = util::today().substr(0, 4);
    auto addCertificate = [&](int applicationId, int volunteerId, int eventId, const std::string& code,
                              double hours) {
        Certificate c;
        c.id = DataStore::nextId(s.certificates);
        c.applicationId = applicationId;
        c.volunteerId = volunteerId;
        c.eventId = eventId;
        c.code = code;
        c.issuedOn = dateOffset(-19);
        c.badge = "Participant";
        c.hours = hours;
        s.certificates.push_back(c);
    };
    addCertificate(a1, rahim, trees, "BVH-" + year + "-DEMO000001", 5.0);
    addCertificate(a2, nusrat, trees, "BVH-" + year + "-DEMO000002", 4.0);

    Feedback f;
    f.id = 1;
    f.eventId = trees;
    f.userId = rahim;
    f.rating = 5;
    f.comment = "Well organised, great team.";
    s.feedback.push_back(f);

    Report r;
    r.id = 1;
    r.reporterId = rahim;
    r.targetType = ReportTarget::Event;
    r.targetId = 4;
    r.reason = "Demo report: location details look incomplete";
    r.createdOn = util::today();
    s.reports.push_back(r);

    Team t;
    t.id = 1;
    t.leaderId = sumi;
    t.name = "Mirpur Rapid Response";
    t.division = "Dhaka";
    t.district = "Dhaka";
    t.upazila = "Mirpur";
    t.members.push_back(rahim);
    s.teams.push_back(t);

    Alert al;
    al.id = 1;
    al.teamId = 1;
    al.senderId = sumi;
    al.message = "Flood relief packing needs 10 extra hands at Savar this weekend.";
    al.sentOn = util::today();
    s.alerts.push_back(al);
}

// =============================================================================
//  VolunteerHubApp : shared core (login, logout, password, lookups) + portal
// =============================================================================
class VolunteerHubApp {
public:
    explicit VolunteerHubApp(const std::string& dataDir) : store_(dataDir) {}

    /// Program entry: loads data, seeds demo data on first run, shows the main menu.
    void run() {
        bool notice = false;
        store_.load();
        seedDefaults();
        if (store_.users.size() <= 1 && store_.events.empty()) {
            seedDemoData(store_);
            persist();
            notice = true;
            std::cout << "First run: demo data was created in the data folder.\n";
        }
        if (store_.skippedRecords() > 0) {
            notice = true;
            std::cout << "Warning: " << store_.skippedRecords()
                      << " malformed data record(s) were skipped while loading.\n";
        }

        if (notice) util::pause();  // let the user read start-up messages

        while (true) {
            util::clearScreen();
            util::printHeader(portalTitle());
            printLoginHints();
            std::cout << "\nMAIN MENU\n  1. Login\n";
            if (registrationOpen()) std::cout << "  2. Register\n";
            std::cout << "  3. Verify a certificate\n  0. Exit\n";
            const int mainChoice = util::readInt("Choose: ", 0, 3);
            if (mainChoice != 0) util::clearScreen();  // login / register open on a fresh screen
            switch (mainChoice) {
                case 1:
                    if (login()) openPortalMenu();
                    break;
                case 2:
                    if (registrationOpen()) registerAccount();
                    else std::cout << "  Accounts for this portal are created by the system.\n";
                    break;
                case 3: verifyCertificate(); break;
                case 0:
                    std::cout << "Thank you for using Bangladesh Volunteer Hub. Goodbye!\n";
                    return;
            }
            util::pause();  // read the result, then back to a fresh main menu
        }
    }

private:
    DataStore store_;
    int currentUserId_ = 0;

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

    /// Records an action in the audit trail and saves it.
    void logAction(const std::string& action) {
        store_.audit.push_back({util::nowStamp(), currentUserId_, util::sanitize(action)});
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
    Application* findApplication(int id) {
        for (Application& a : store_.applications) if (a.id == id) return &a;
        return nullptr;
    }
    Team* findTeam(int id) {
        for (Team& t : store_.teams) if (t.id == id) return &t;
        return nullptr;
    }
    User& me() {
        User* u = findUser(currentUserId_);
        if (!u) throw std::logic_error("No user is logged in.");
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

    /// Hours verified by coordinators on completed programmes (V-R4).
    double verifiedHours(int volunteerId) const {
        double total = 0.0;
        for (const Application& a : store_.applications) {
            if (a.volunteerId != volunteerId || !a.attended) continue;
            for (const Event& e : store_.events) {
                if (e.id == a.eventId && e.status == EventStatus::Completed) total += a.hours;
            }
        }
        return total;
    }

    static std::string badgeForHours(double hours) {
        if (hours >= 100) return "Gold Volunteer";
        if (hours >= 50) return "Silver Volunteer";
        if (hours >= 10) return "Bronze Volunteer";
        return "Participant";
    }

    /// Events the current user organises or coordinates (and that are not removed).
    std::vector<Event*> managedEvents() {
        std::vector<Event*> list;
        for (Event& e : store_.events) {
            if (e.status == EventStatus::Removed) continue;
            if (e.organiserId == currentUserId_ || e.coordinatorId == currentUserId_) {
                list.push_back(&e);
            }
        }
        return list;
    }

    void printEvent(const Event& e) {
        std::cout << "[" << e.id << "] " << e.title << "  (" << e.category << ")\n"
                  << "     Where   : " << locationText(e.division, e.district, e.upazila) << "\n"
                  << "     When    : " << e.date << " | " << e.durationHours << " hour(s)\n"
                  << "     Skills  : " << (e.skills.empty() ? "none required" : e.skills)
                  << " | SDG: " << (e.sdg == 0 ? std::string("-") : std::to_string(e.sdg)) << "\n"
                  << "     Seats   : " << acceptedCount(e.id) << "/" << e.capacity
                  << " filled | Status: " << eventStatusName(e.status) << "\n"
                  << "     Host    : " << userName(e.organiserId);
        if (!e.eligibility.empty()) std::cout << " | Eligibility: " << e.eligibility;
        std::cout << "\n";
    }

    std::string chooseDivision() {
        for (std::size_t i = 0; i < kDivisions.size(); ++i) {
            std::cout << "  " << (i + 1) << ". " << kDivisions[i] << "\n";
        }
        const int choice = util::readInt("Division: ", 1, static_cast<int>(kDivisions.size()));
        return kDivisions[static_cast<std::size_t>(choice - 1)];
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

    static bool validUsername(const std::string& s) {
        if (s.size() < 3 || s.size() > 20) return false;
        return std::all_of(s.begin(), s.end(), [](unsigned char c) {
            return std::isalnum(c) || c == '_';
        });
    }

    static bool strongPassword(const std::string& p) {
        if (p.size() < 6) return false;
        const bool letter = std::any_of(p.begin(), p.end(),
                                        [](unsigned char c) { return std::isalpha(c) != 0; });
        const bool digit = std::any_of(p.begin(), p.end(),
                                       [](unsigned char c) { return std::isdigit(c) != 0; });
        return letter && digit;
    }

    // -------------------------------------------------------------------------
    //  Login / logout / password (shared by all portals)
    // -------------------------------------------------------------------------

    /// Reads username + unique password for a new account (same rules as the main app).
    void collectCredentials(User& user) {
        while (true) {
            user.username = util::readRequired("Username (3-20 letters, digits or _): ");
            if (!validUsername(user.username)) {
                std::cout << "  Invalid username format.\n";
            } else if (findUserByName(user.username)) {
                std::cout << "  That username is already taken.\n";
            } else {
                break;
            }
        }
        while (true) {
            const std::string pw = util::readPassword("Password (min 6 chars, letters + digits): ");
            if (!strongPassword(pw)) {
                std::cout << "  Weak password: use at least 6 characters with a letter and a digit.\n";
                continue;
            }
            if (util::readPassword("Confirm password: ") != pw) {
                std::cout << "  Passwords do not match.\n";
                continue;
            }
            user.passwordRecord = util::createPasswordRecord(pw);
            break;
        }
    }

    bool login() {
        util::printHeader("Login");
        for (int attempt = 1; attempt <= 3; ++attempt) {
            const std::string username = util::readLine("Username: ");
            const std::string password = util::readPassword("Password: ");
            User* user = findUserByName(username);
            if (user && user->active && util::verifyPassword(password, user->passwordRecord)) {
                if (!roleAllowed(user->role)) {
                    std::cout << "  This portal is not for " << roleName(user->role)
                              << " accounts. Please use the matching program.\n";
                    return false;
                }
                currentUserId_ = user->id;
                logAction("Login");
                std::cout << "\nWelcome, " << user->fullName << " (" << roleName(user->role)
                          << ")!\n";
                return true;
            }
            std::cout << "  Invalid credentials or inactive account. Attempt " << attempt
                      << " of 3.\n";
        }
        std::cout << "Too many failed attempts. Returning to the main menu.\n";
        return false;
    }

    void logout() {
        logAction("Logout");
        currentUserId_ = 0;
        std::cout << "You have been logged out.\n";
    }

    void changePassword() {
        const std::string current = util::readPassword("Current password: ");
        if (!util::verifyPassword(current, me().passwordRecord)) {
            std::cout << "  Incorrect current password.\n";
            return;
        }
        const std::string fresh = util::readPassword("New password (min 6 chars, letters + digits): ");
        if (!strongPassword(fresh)) {
            std::cout << "  Weak password. Password not changed.\n";
            return;
        }
        if (util::readPassword("Confirm new password: ") != fresh) {
            std::cout << "  Passwords do not match. Password not changed.\n";
            return;
        }
        me().passwordRecord = util::createPasswordRecord(fresh);
        logAction("Changed password");
        std::cout << "Password updated.\n";
    }

    // -------------------------------------------------------------------------
    //  Certificates (rendering + public verification, V-R5)
    // -------------------------------------------------------------------------

    std::string renderCertificate(const Certificate& c) {
        const Event* e = findEvent(c.eventId);
        const std::string line(60, '=');
        std::ostringstream os;
        os << line << "\n"
           << "        BANGLADESH VOLUNTEER HUB - CERTIFICATE OF SERVICE\n"
           << line << "\n"
           << " This is to certify that\n\n"
           << "     " << userName(c.volunteerId) << "\n\n"
           << " successfully completed the programme\n\n"
           << "     " << (e ? e->title : "(removed event)") << "\n"
           << "     Date     : " << (e ? e->date : "-") << "\n"
           << "     Hosted by: " << (e ? userName(e->organiserId) : "-") << "\n"
           << "     Verified service hours: " << util::formatHours(c.hours) << "\n"
           << "     Recognition badge     : " << c.badge << "\n\n"
           << " Issued on          : " << c.issuedOn << "\n"
           << " Verification code  : " << c.code << "\n"
           << " QR payload         : bvh://verify/" << c.code << "\n"
           << line << "\n";
        return os.str();
    }

    /// Public check: anyone can verify a certificate by its code (no login needed).
    void verifyCertificate() {
        util::printHeader("Certificate Verification");
        const std::string code = util::toUpper(util::readRequired("Verification code: "));
        for (const Certificate& c : store_.certificates) {
            if (c.code != code) continue;
            std::cout << "\nVALID CERTIFICATE\n" << renderCertificate(c);
            return;
        }
        std::cout << "No certificate was found with that code. It may be invalid or forged.\n";
    }


    // -------------------------------------------------------------------------
    //  Portal hooks used by the shared core
    // -------------------------------------------------------------------------
    static const char* portalTitle() { return "BANGLADESH VOLUNTEER HUB - INDUSTRY PORTAL"; }
    static bool roleAllowed(Role r) { return r == Role::Organisation || r == Role::Corporate; }
    static bool registrationOpen() { return true; }

    void printLoginHints() const {
        std::cout << "  Publish opportunities, recruit volunteers and issue verified certificates.\n"
                     "  Demo accounts: helping_bd (NGO) / techcorp (corporate) / new_hope (pending)\n"
                     "  Password for all demo accounts: Pass@123\n";
    }

    void openPortalMenu() {
        while (currentUserId_ != 0) runIndustryMenu(me().role == Role::Corporate);
    }

    // -------------------------------------------------------------------------
    //  FR1 : Organisation / corporate registration
    // -------------------------------------------------------------------------
    void registerAccount() {
        util::printHeader("Organisation / Corporate Registration");
        std::cout << "Register as:\n"
                     "  1. Organisation (NGO / social entity)\n"
                     "  2. Corporate / Industry participant\n"
                     "  0. Cancel\n";
        const int choice = util::readInt("Choose: ", 0, 2);
        if (choice == 0) return;

        User user;
        user.role = (choice == 1) ? Role::Organisation : Role::Corporate;
        collectCredentials(user);
        user.fullName = util::readRequired(user.role == Role::Organisation ? "Organisation name: "
                                                                           : "Company / team name: ");
        std::cout << "Select your division:\n";
        user.division = chooseDivision();
        user.district = util::readRequired("District: ");
        user.upazila = util::readRequired("Upazila: ");
        if (user.role == Role::Corporate) {
            user.skills = util::readLine("Staff skills available (comma separated, optional): ");
            user.interests = util::readLine("Interests (comma separated, optional): ");
            user.availability = util::readLine("Availability (e.g. Weekends, optional): ");
        }
        user.document = util::readRequired("Registration / TIN / credential reference no.: ");
        user.verification = Verification::Pending;

        user.id = DataStore::nextId(store_.users);
        store_.users.push_back(user);
        persist();
        std::cout << "\nRegistration successful! Your username is '" << user.username << "'.\n"
                  << "Your account is pending administrator verification. You can log in,\n"
                     "but you cannot publish opportunities until you are verified.\n";
    }

    // -------------------------------------------------------------------------
    //  Industry menu and dashboard
    // -------------------------------------------------------------------------

    enum class Page {
        None = 0, Dashboard = 1, CreateEvent = 2, ManageEvents = 3, AssignCoordinator = 4,
        ProgrammeImpact = 5, Profile = 6, Report = 7, ChangePassword = 8,
        Search = 9, Apply = 10, MyApplications = 11, Certificates = 12,  // 9-12: corporate staff
        TrainingPaid = 13  // NEW: training programmes & paid events (all industry accounts)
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
            case Page::CreateEvent: createEvent(); break;
            case Page::ManageEvents: manageEventsMenu(); break;
            case Page::AssignCoordinator: assignCoordinator(); break;
            case Page::ProgrammeImpact: showProgrammeImpact(); break;
            case Page::Profile: updateProfile(); break;
            case Page::Report: reportContent(); break;
            case Page::ChangePassword: changePassword(); break;
            case Page::Search: searchEvents(); break;
            case Page::Apply: applyToEvent(); break;
            case Page::MyApplications: showMyApplications(); activityHistory(); break;
            case Page::Certificates: showMyCertificates(); break;
            case Page::TrainingPaid: trainingAndPaidMenu(); break;
            case Page::None: break;
        }
    }

    /// The related screens offered after each screen.
    std::vector<Shortcut> shortcutsFor(Page page) {
        const Shortcut dashboard{"Back to the dashboard", Page::Dashboard};
        switch (page) {
            case Page::Dashboard: {
                const long myEvents = std::count_if(
                    store_.events.begin(), store_.events.end(),
                    [&](const Event& e) { return e.organiserId == currentUserId_; });
                std::vector<Shortcut> list = {
                    {"Create an opportunity / event", Page::CreateEvent},
                    {"Manage my events (" + std::to_string(myEvents) + ")", Page::ManageEvents},
                    {"Assign an event coordinator", Page::AssignCoordinator},
                    {"Programme impact / CSR report", Page::ProgrammeImpact}};
                if (me().role == Role::Corporate) {
                    list.push_back({"Search opportunities for our staff", Page::Search});
                    list.push_back({"Our staff's applications & activity", Page::MyApplications});
                }
                list.push_back({"Training programmes & paid events", Page::TrainingPaid});
                return list;
            }
            case Page::CreateEvent:
                return {{"Manage my events", Page::ManageEvents},
                        {"Assign an event coordinator", Page::AssignCoordinator}, dashboard};
            case Page::ManageEvents:
                return {{"Assign an event coordinator", Page::AssignCoordinator},
                        {"Programme impact / CSR report", Page::ProgrammeImpact},
                        {"Create an opportunity / event", Page::CreateEvent}, dashboard};
            case Page::AssignCoordinator:
                return {{"Manage my events", Page::ManageEvents}, dashboard};
            case Page::ProgrammeImpact:
                return {{"Manage my events", Page::ManageEvents},
                        {"Create an opportunity / event", Page::CreateEvent}, dashboard};
            case Page::Profile:
                return {{"Create an opportunity / event", Page::CreateEvent}, dashboard};
            case Page::Report:
            case Page::ChangePassword:
                return {dashboard};
            case Page::Search:
                return {{"Apply for an opportunity", Page::Apply},
                        {"Our staff's applications & activity", Page::MyApplications}, dashboard};
            case Page::Apply:
                return {{"Our staff's applications & activity", Page::MyApplications},
                        {"Search opportunities for our staff", Page::Search}, dashboard};
            case Page::MyApplications:
                return {{"Our staff's certificates", Page::Certificates},
                        {"Search opportunities for our staff", Page::Search}, dashboard};
            case Page::Certificates:
                return {{"Our staff's applications & activity", Page::MyApplications}, dashboard};
            case Page::TrainingPaid: return {};  // own menu loop
            case Page::None: break;
        }
        return {};
    }

    void runIndustryMenu(bool corporate) {
        util::clearScreen();
        std::cout << "Logged in as: " << me().fullName << " (" << roleName(me().role) << ")\n";
        std::cout << "\n" << (corporate ? "CORPORATE" : "ORGANISATION") << " MENU\n"
                  << "  1. Dashboard\n"
                     "  2. Create an opportunity / event\n"
                     "  3. Manage my events (applications, schedule, attendance, completion)\n"
                     "  4. Assign an event coordinator\n"
                     "  5. Programme impact / CSR report\n"
                     "  6. Update my profile\n"
                     "  7. Report a profile or opportunity\n"
                     "  8. Change password\n";
        if (corporate) {
            std::cout << "  9. Search & filter opportunities (for our staff)\n"
                         " 10. Apply / register for an opportunity\n"
                         " 11. My applications & activity history\n"
                         " 12. My certificates\n";
        }
        std::cout << " 13. Training programmes & paid events (for volunteers)\n";
        std::cout << "  0. Logout\n";
        const int choice = util::readInt("Choose: ", 0, 13);
        if (!corporate && choice > 8 && choice < 13) {
            std::cout << "  That option is only for corporate accounts.\n";
            util::pause();
            return;
        }
        if (choice == 0) {
            logout();
            return;
        }
        runPage(static_cast<Page>(choice));  // menu numbers 1..N match the Page values
    }


    void showDashboard() {
        util::printHeader("Dashboard");
        const User& u = me();
        std::cout << u.fullName << " - " << roleName(u.role) << "\n"
                  << "Verification status: " << verificationName(u.verification);
        if (u.verification != Verification::Verified) {
            std::cout << "  (publishing is disabled until an administrator verifies you)";
        }
        std::cout << "\n" << std::string(40, '-') << "\n";
        showManagerDashboard();
        if (u.role == Role::Corporate) {
            std::cout << "\nOur staff as volunteers:\n";
            showVolunteerDashboard();
        }
    }

    void showVolunteerDashboard() {
        int pending = 0, shortlisted = 0, accepted = 0, rejected = 0;
        for (const Application& a : store_.applications) {
            if (a.volunteerId != currentUserId_) continue;
            switch (a.status) {
                case AppStatus::Pending:     ++pending; break;
                case AppStatus::Shortlisted: ++shortlisted; break;
                case AppStatus::Accepted:    ++accepted; break;
                case AppStatus::Rejected:    ++rejected; break;
            }
        }
        int certificates = 0;
        for (const Certificate& c : store_.certificates) if (c.volunteerId == currentUserId_) ++certificates;
        const double hours = verifiedHours(currentUserId_);
        std::cout << "Applications    : " << pending << " pending, " << shortlisted
                  << " shortlisted, " << accepted << " accepted, " << rejected << " rejected\n"
                  << "Verified hours  : " << util::formatHours(hours) << "\n"
                  << "Badge           : " << badgeForHours(hours) << "\n"
                  << "Certificates    : " << certificates << "\n";
    }

    void showManagerDashboard() {
        int total = 0, open = 0, completed = 0, pendingApps = 0, accepted = 0;
        double hoursDelivered = 0.0;
        for (const Event& e : store_.events) {
            if (e.status == EventStatus::Removed) continue;
            if (e.organiserId != currentUserId_ && e.coordinatorId != currentUserId_) continue;
            ++total;
            if (e.status == EventStatus::Open) ++open;
            if (e.status == EventStatus::Completed) ++completed;
            for (const Application& a : store_.applications) {
                if (a.eventId != e.id) continue;
                if (a.status == AppStatus::Pending) ++pendingApps;
                if (a.status == AppStatus::Accepted) ++accepted;
                if (e.status == EventStatus::Completed && a.attended) hoursDelivered += a.hours;
            }
        }
        std::cout << "Events managed          : " << total << " (" << open << " open, " << completed
                  << " completed)\n"
                  << "Applications to review  : " << pendingApps << "\n"
                  << "Accepted volunteers     : " << accepted << "\n"
                  << "Verified hours delivered: " << util::formatHours(hoursDelivered) << "\n";
    }

    /// CSR / impact report for the programmes this account organises or coordinates.
    /// Printed on screen and saved to data/impact_<username>.txt for sponsors.
    void showProgrammeImpact() {
        std::ostringstream os;
        os << "PROGRAMME IMPACT REPORT - " << me().fullName << " (" << util::today() << ")\n"
           << std::string(64, '-') << "\n";

        int events = 0, completed = 0, accepted = 0, attended = 0, ratings = 0;
        double hours = 0.0, ratingSum = 0.0;
        std::set<int> distinctVolunteers;
        for (const Event& e : store_.events) {
            if (e.status == EventStatus::Removed) continue;
            if (e.organiserId != currentUserId_ && e.coordinatorId != currentUserId_) continue;
            ++events;
            if (e.status == EventStatus::Completed) ++completed;

            int eventAccepted = 0, eventAttended = 0;
            double eventHours = 0.0;
            for (const Application& a : store_.applications) {
                if (a.eventId != e.id || a.status != AppStatus::Accepted) continue;
                ++eventAccepted;
                if (a.attended) {
                    ++eventAttended;
                    eventHours += a.hours;
                    distinctVolunteers.insert(a.volunteerId);
                }
            }
            int eventRatings = 0;
            double eventRatingSum = 0.0;
            for (const Feedback& f : store_.feedback) {
                if (f.eventId != e.id) continue;
                ++eventRatings;
                eventRatingSum += f.rating;
            }
            accepted += eventAccepted;
            attended += eventAttended;
            ratings += eventRatings;
            ratingSum += eventRatingSum;
            if (e.status == EventStatus::Completed) hours += eventHours;

            os << "[" << e.id << "] " << e.title << " | " << e.date << " | "
               << eventStatusName(e.status) << "\n     accepted " << eventAccepted << ", attended "
               << eventAttended << ", verified hours "
               << (e.status == EventStatus::Completed ? util::formatHours(eventHours)
                                                      : std::string("pending completion"))
               << ", rating "
               << (eventRatings == 0 ? std::string("n/a")
                                     : util::formatHours(eventRatingSum / eventRatings) + "/5")
               << "\n";
        }
        if (events == 0) {
            std::cout << "You have no events yet, so there is nothing to report.\n";
            return;
        }
        os << std::string(64, '-') << "\n"
           << "Events organised / coordinated : " << events << " (" << completed << " completed)\n"
           << "Volunteers accepted            : " << accepted << "\n"
           << "Volunteers who attended        : " << attended << "\n"
           << "Distinct volunteers reached    : " << distinctVolunteers.size() << "\n"
           << "Verified service hours         : " << util::formatHours(hours) << "\n"
           << "Average rating                 : "
           << (ratings == 0 ? std::string("n/a")
                            : util::formatHours(ratingSum / ratings) + "/5 (" +
                                  std::to_string(ratings) + " review(s))")
           << "\n";

        util::printHeader("Programme Impact Report");
        std::cout << os.str();
        const std::string file = util::joinPath(store_.directory(), "impact_" + me().username + ".txt");
        std::ofstream out(file.c_str(), std::ios::trunc);
        if (out) {
            out << os.str();
            std::cout << "Report saved to " << file << "\n";
        }
        logAction("Generated programme impact report");
    }

    // -------------------------------------------------------------------------
    //  Profile
    // -------------------------------------------------------------------------
    void updateProfile() {
        util::printHeader("My Profile");
        User& u = me();
        std::cout << "Name         : " << u.fullName << "\n"
                  << "Username     : " << u.username << "\n"
                  << "Role         : " << roleName(u.role) << "\n"
                  << "Location     : " << locationText(u.division, u.district, u.upazila) << "\n"
                  << "Skills       : " << (u.skills.empty() ? "-" : u.skills) << "\n"
                  << "Interests    : " << (u.interests.empty() ? "-" : u.interests) << "\n"
                  << "Availability : " << (u.availability.empty() ? "-" : u.availability) << "\n";
        if (!util::confirm("Update your profile?")) return;

        std::cout << "(Leave a field blank to keep its current value.)\n";
        std::string value = util::readLine("Full name: ");
        if (!value.empty()) u.fullName = value;
        if (util::confirm("Change division?")) u.division = chooseDivision();
        value = util::readLine("District: ");
        if (!value.empty()) u.district = value;
        value = util::readLine("Upazila: ");
        if (!value.empty()) u.upazila = value;
        value = util::readLine("Skills (comma separated): ");
        if (!value.empty()) u.skills = value;
        value = util::readLine("Interests (comma separated): ");
        if (!value.empty()) u.interests = value;
        value = util::readLine("Availability: ");
        if (!value.empty()) u.availability = value;

        logAction("Updated profile");
        std::cout << "Profile updated.\n";
    }

    // -------------------------------------------------------------------------
    //  FR6 : Create events, assign coordinators
    // -------------------------------------------------------------------------

    void createEvent() {
        User& u = me();
        if (u.verification != Verification::Verified) {
            std::cout << "Your account is " << verificationName(u.verification)
                      << ". Only verified accounts can publish opportunities.\n";
            return;
        }
        util::printHeader("Create Opportunity / Event");
        Event e;
        e.organiserId = u.id;
        e.title = util::readRequired("Title: ");
        std::cout << "Category:\n";
        e.category = chooseCategory();
        std::cout << "Division:\n";
        e.division = chooseDivision();
        e.district = util::readRequired("District: ");
        e.upazila = util::readRequired("Upazila: ");
        while (true) {
            e.date = util::readDate("Event date (YYYY-MM-DD): ");
            if (e.date >= util::today()) break;
            std::cout << "  The date cannot be in the past (today is " << util::today() << ").\n";
        }
        e.durationHours = util::readInt("Duration in hours (1-240): ", 1, 240);
        e.skills = util::readLine("Required skills (comma separated, optional): ");
        e.eligibility = util::readLine("Eligibility notes (optional): ");
        e.capacity = util::readInt("Volunteer capacity (1-10000): ", 1, 10000);
        e.sdg = std::max(0, util::readInt("SDG number (1-17, 0 if none): ", 0, 17));
        e.tasks = util::readLine("Task description (optional): ");

        const std::string coordinatorName = util::readLine("Coordinator username (blank = myself): ");
        if (!coordinatorName.empty()) {
            const User* c = findUserByName(coordinatorName);
            if (c && c->role == Role::EventCoordinator && c->active) {
                e.coordinatorId = c->id;
            } else {
                std::cout << "  No active Event Coordinator with that username; you will manage "
                             "the event yourself.\n";
            }
        }

        e.id = DataStore::nextId(store_.events);
        store_.events.push_back(e);
        logAction("Created event #" + std::to_string(e.id) + " " + e.title);
        std::cout << "Event created with id " << e.id << ".\n";
    }

    void assignCoordinator() {
        const std::vector<Event*> mine = managedEvents();
        std::vector<Event*> owned;
        for (Event* e : mine) if (e->organiserId == currentUserId_) owned.push_back(e);
        if (owned.empty()) {
            std::cout << "You have not created any events.\n";
            return;
        }
        for (const Event* e : owned) printEvent(*e);
        const int id = util::readInt("Event id (0 = back): ", 0, 1000000);
        if (id == 0) return;
        Event* chosen = nullptr;
        for (Event* e : owned) if (e->id == id) chosen = e;
        if (!chosen) {
            std::cout << "  That is not one of your events.\n";
            return;
        }
        const std::string name = util::readRequired("Coordinator username: ");
        const User* c = findUserByName(name);
        if (!c || c->role != Role::EventCoordinator || !c->active) {
            std::cout << "  No active Event Coordinator with that username.\n";
            return;
        }
        chosen->coordinatorId = c->id;
        logAction("Assigned coordinator " + c->username + " to event #" + std::to_string(id));
        std::cout << "Coordinator assigned.\n";
    }

    // -------------------------------------------------------------------------
    //  FR7 / FR8 : Search and apply (corporate staff)
    // -------------------------------------------------------------------------

    bool isBrowsable(const Event& e) const {
        return e.status == EventStatus::Open && e.date >= util::today();
    }

    void searchEvents() {
        util::printHeader("Search & Filter Opportunities");
        std::cout << "Leave any filter blank to skip it.\n";
        const std::string location = util::readLine("Location contains (division/district/upazila): ");
        const std::string category = util::readLine("Category contains: ");
        const std::string skill = util::readLine("Skill contains: ");
        const std::string fromDate = util::readOptionalDate("On or after date (YYYY-MM-DD): ");
        const int maxDuration = util::readOptionalInt("Maximum duration in hours: ", 1, 240);
        const int sdg = util::readOptionalInt("SDG number (1-17): ", 1, 17);

        int found = 0;
        for (const Event& e : store_.events) {
            if (!isBrowsable(e)) continue;
            if (!location.empty() &&
                !util::containsIgnoreCase(locationText(e.division, e.district, e.upazila), location))
                continue;
            if (!category.empty() && !util::containsIgnoreCase(e.category, category)) continue;
            if (!skill.empty() && !util::containsIgnoreCase(e.skills, skill)) continue;
            if (!fromDate.empty() && e.date < fromDate) continue;
            if (maxDuration != -1 && e.durationHours > maxDuration) continue;
            if (sdg != -1 && e.sdg != sdg) continue;
            printEvent(e);
            ++found;
        }
        std::cout << (found == 0 ? "No opportunities match your filters.\n"
                                 : "\n" + std::to_string(found) + " opportunity(ies) found.\n");
    }

    void applyToEvent() {
        util::printHeader("Apply / Register");
        const int eventId = util::readInt("Event id (0 = back): ", 0, 1000000);
        if (eventId == 0) return;
        const Event* e = findEvent(eventId);
        if (!e || !isBrowsable(*e)) {
            std::cout << "  That opportunity is not open for applications.\n";
            return;
        }
        if (e->organiserId == currentUserId_ || e->coordinatorId == currentUserId_) {
            std::cout << "  You cannot apply to an event you manage.\n";
            return;
        }
        for (const Application& a : store_.applications) {
            if (a.eventId == eventId && a.volunteerId == currentUserId_) {
                std::cout << "  You have already applied (status: " << appStatusName(a.status)
                          << ").\n";
                return;
            }
        }
        if (acceptedCount(eventId) >= e->capacity) {
            std::cout << "  Sorry, this opportunity is full.\n";
            return;
        }
        printEvent(*e);
        if (!util::confirm("Submit your application?")) return;

        Application app;
        app.id = DataStore::nextId(store_.applications);
        app.eventId = eventId;
        app.volunteerId = currentUserId_;
        app.appliedOn = util::today();
        store_.applications.push_back(app);
        logAction("Applied to event #" + std::to_string(eventId));
        std::cout << "Application submitted (id " << app.id << ").\n";
    }

    void showMyApplications() {
        util::printHeader("My Applications");
        bool any = false;
        for (const Application& a : store_.applications) {
            if (a.volunteerId != currentUserId_) continue;
            any = true;
            const Event* e = findEvent(a.eventId);
            std::cout << "[" << a.id << "] " << (e ? e->title : "(removed)") << " | "
                      << (e ? e->date : "-") << " | " << appStatusName(a.status);
            if (a.attended) std::cout << " | attended " << util::formatHours(a.hours) << " h";
            std::cout << "\n";
        }
        if (!any) std::cout << "You have not applied to any opportunity yet.\n";
    }

    // -------------------------------------------------------------------------
    //  FR9 / FR11 / FR12 / FR13 : Event management, attendance, certificates
    // -------------------------------------------------------------------------

    void manageEventsMenu() {
        util::printHeader("Manage Events");
        const std::vector<Event*> mine = managedEvents();
        if (mine.empty()) {
            std::cout << "You have no events to manage.\n";
            return;
        }
        for (const Event* e : mine) printEvent(*e);
        const int id = util::readInt("Select event id (0 = back): ", 0, 1000000);
        if (id == 0) return;
        const Event* selected = nullptr;
        for (const Event* e : mine) if (e->id == id) selected = e;
        if (!selected) {
            std::cout << "  You do not manage that event.\n";
            return;
        }
        const int eventId = selected->id;  // keep the id; re-find the event after any change

        while (true) {
            Event* e = findEvent(eventId);
            if (!e) return;
            std::cout << "\nEVENT [" << e->id << "] " << e->title << " (" << eventStatusName(e->status)
                      << ")\n"
                         "  1. Review applications\n"
                         "  2. Update schedule, tasks & capacity\n"
                         "  3. Record attendance & service hours\n"
                         "  4. Complete event & issue certificates\n"
                         "  5. View volunteer feedback\n"
                         "  0. Back\n";
            switch (util::readInt("Choose: ", 0, 5)) {
                case 1: manageApplications(eventId); break;
                case 2: updateSchedule(eventId); break;
                case 3: recordAttendance(eventId); break;
                case 4: completeEvent(eventId); break;
                case 5: viewEventFeedback(eventId); break;
                case 0: return;
            }
        }
    }

    void manageApplications(int eventId) {
        const Event* e = findEvent(eventId);
        if (!e) return;
        if (e->status == EventStatus::Completed) {
            std::cout << "This event is completed; applications are locked.\n";
            return;
        }
        while (true) {
            util::printHeader("Applications - " + e->title);
            std::vector<int> ids;
            for (const Application& a : store_.applications) {
                if (a.eventId != eventId) continue;
                const User* v = findUser(a.volunteerId);
                ids.push_back(a.id);
                std::cout << "[" << a.id << "] " << (v ? v->fullName : "(unknown)") << " | "
                          << (v ? locationText(v->division, v->district, v->upazila) : "-")
                          << " | skills: " << ((v && !v->skills.empty()) ? v->skills : "-")
                          << " | " << appStatusName(a.status) << "\n";
            }
            if (ids.empty()) {
                std::cout << "No applications received yet.\n";
                return;
            }
            std::cout << "Seats filled: " << acceptedCount(eventId) << "/" << e->capacity << "\n";
            const int appId = util::readInt("Application id to update (0 = back): ", 0, 1000000);
            if (appId == 0) return;
            Application* app = findApplication(appId);
            if (!app || app->eventId != eventId) {
                std::cout << "  Invalid application id.\n";
                continue;
            }
            std::cout << "  1. Shortlist\n  2. Accept\n  3. Reject\n  0. Cancel\n";
            const int decision = util::readInt("Decision: ", 0, 3);
            if (decision == 1) {
                app->status = AppStatus::Shortlisted;
            } else if (decision == 2) {
                if (app->status != AppStatus::Accepted && acceptedCount(eventId) >= e->capacity) {
                    std::cout << "  Capacity reached; cannot accept more volunteers.\n";
                    continue;
                }
                app->status = AppStatus::Accepted;
            } else if (decision == 3) {
                if (app->attended) {
                    std::cout << "  Attendance is already recorded; cannot reject.\n";
                    continue;
                }
                app->status = AppStatus::Rejected;
            } else {
                continue;
            }
            logAction("Application #" + std::to_string(appId) + " set to " +
                      appStatusName(app->status));
            std::cout << "Application updated.\n";
        }
    }

    void updateSchedule(int eventId) {
        Event* e = findEvent(eventId);
        if (!e) return;
        if (e->status == EventStatus::Completed) {
            std::cout << "A completed event cannot be changed.\n";
            return;
        }
        std::cout << "  1. Change date\n  2. Change duration\n  3. Change capacity\n"
                     "  4. Change task description\n  5. Open / close applications\n  0. Back\n";
        switch (util::readInt("Choose: ", 0, 5)) {
            case 1: {
                const std::string date = util::readDate("New date (YYYY-MM-DD): ");
                if (date < util::today()) {
                    std::cout << "  The date cannot be in the past.\n";
                    return;
                }
                e->date = date;
                break;
            }
            case 2: e->durationHours = util::readInt("New duration in hours (1-240): ", 1, 240); break;
            case 3: {
                const int capacity = util::readInt("New capacity (1-10000): ", 1, 10000);
                if (capacity < acceptedCount(eventId)) {
                    std::cout << "  Capacity cannot be lower than the accepted volunteers ("
                              << acceptedCount(eventId) << ").\n";
                    return;
                }
                e->capacity = capacity;
                break;
            }
            case 4: e->tasks = util::readLine("Task description: "); break;
            case 5: e->status = (e->status == EventStatus::Open) ? EventStatus::Closed
                                                                 : EventStatus::Open;
                std::cout << "Event is now " << eventStatusName(e->status) << ".\n";
                break;
            case 0: return;
        }
        logAction("Updated schedule of event #" + std::to_string(eventId));
        std::cout << "Event updated.\n";
    }

    void recordAttendance(int eventId) {
        Event* e = findEvent(eventId);
        if (!e) return;
        if (e->status == EventStatus::Completed) {
            std::cout << "This event is already completed.\n";
            return;
        }
        if (e->date > util::today()) {
            std::cout << "Attendance can only be recorded on or after the event date (" << e->date
                      << ").\n";
            return;
        }
        while (true) {
            util::printHeader("Attendance - " + e->title);
            bool any = false;
            for (const Application& a : store_.applications) {
                if (a.eventId != eventId || a.status != AppStatus::Accepted) continue;
                any = true;
                std::cout << "[" << a.id << "] " << userName(a.volunteerId) << " | "
                          << (a.attended ? "Present, " + util::formatHours(a.hours) + " h"
                                         : "Not recorded / absent")
                          << "\n";
            }
            if (!any) {
                std::cout << "There are no accepted volunteers.\n";
                return;
            }
            const int appId = util::readInt("Application id (0 = done): ", 0, 1000000);
            if (appId == 0) return;
            Application* app = findApplication(appId);
            if (!app || app->eventId != eventId || app->status != AppStatus::Accepted) {
                std::cout << "  Choose an id from the accepted list.\n";
                continue;
            }
            if (util::confirm("Was " + userName(app->volunteerId) + " present?")) {
                app->hours = util::readDouble("Verified service hours (0.5-" +
                                                  std::to_string(e->durationHours) + "): ",
                                              0.5, static_cast<double>(e->durationHours));
                app->attended = true;
            } else {
                app->attended = false;
                app->hours = 0.0;
            }
            logAction("Recorded attendance for application #" + std::to_string(appId));
            std::cout << "Attendance saved.\n";
        }
    }

    std::string makeCertificateCode(int applicationId, int volunteerId, int eventId) {
        const std::string year = util::today().substr(0, 4);
        while (true) {
            const std::string raw = std::to_string(applicationId) + ":" +
                                    std::to_string(volunteerId) + ":" + std::to_string(eventId) +
                                    ":" + util::generateSalt();
            const std::string code =
                "BVH-" + year + "-" + util::toUpper(util::hashText(raw, "BVH-CERT").substr(0, 10));
            const bool taken = std::any_of(store_.certificates.begin(), store_.certificates.end(),
                                           [&](const Certificate& c) { return c.code == code; });
            if (!taken) return code;
        }
    }

    void completeEvent(int eventId) {
        Event* e = findEvent(eventId);
        if (!e) return;
        if (e->status == EventStatus::Completed) {
            std::cout << "This event is already completed.\n";
            return;
        }
        if (e->date > util::today()) {
            std::cout << "An event can only be completed on or after its date (" << e->date << ").\n";
            return;
        }
        if (!util::confirm("Complete the event and issue certificates? This cannot be undone")) return;

        e->status = EventStatus::Completed;  // hours become "verified" from this point
        int issued = 0;
        for (const Application& a : store_.applications) {
            if (a.eventId != eventId || a.status != AppStatus::Accepted || !a.attended) continue;
            const bool exists = std::any_of(store_.certificates.begin(), store_.certificates.end(),
                                            [&](const Certificate& c) { return c.applicationId == a.id; });
            if (exists) continue;

            Certificate cert;
            cert.id = DataStore::nextId(store_.certificates);
            cert.applicationId = a.id;
            cert.volunteerId = a.volunteerId;
            cert.eventId = eventId;
            cert.code = makeCertificateCode(a.id, a.volunteerId, eventId);
            cert.issuedOn = util::today();
            cert.hours = a.hours;
            cert.badge = badgeForHours(verifiedHours(a.volunteerId));
            store_.certificates.push_back(cert);
            ++issued;
        }
        logAction("Completed event #" + std::to_string(eventId) + ", certificates issued: " +
                  std::to_string(issued));
        std::cout << "Event completed. " << issued << " certificate(s) issued.\n";
    }

    void viewEventFeedback(int eventId) {
        bool any = false;
        double sum = 0;
        int count = 0;
        for (const Feedback& f : store_.feedback) {
            if (f.eventId != eventId) continue;
            any = true;
            sum += f.rating;
            ++count;
            std::cout << "  " << f.rating << "/5 by " << userName(f.userId) << ": "
                      << (f.comment.empty() ? "(no comment)" : f.comment) << "\n";
        }
        if (!any) {
            std::cout << "No feedback has been submitted yet.\n";
            return;
        }
        std::cout << "Average rating: " << std::fixed << std::setprecision(1) << (sum / count)
                  << "/5 from " << count << " review(s).\n";
        std::cout.unsetf(std::ios::floatfield);
    }

    // -------------------------------------------------------------------------
    //  History, certificates and reporting
    // -------------------------------------------------------------------------

    void activityHistory() {
        util::printHeader("Activity History & Service Hours");
        bool any = false;
        for (const Application& a : store_.applications) {
            if (a.volunteerId != currentUserId_ || !a.attended) continue;
            const Event* e = findEvent(a.eventId);
            if (!e || e->status != EventStatus::Completed) continue;
            any = true;
            std::cout << e->date << " | " << e->title << " | " << e->category << " | "
                      << util::formatHours(a.hours) << " h\n";
        }
        if (!any) std::cout << "No completed programmes yet.\n";

        const double hours = verifiedHours(currentUserId_);
        std::cout << "\nTotal verified service hours : " << util::formatHours(hours) << "\n"
                  << "Current recognition badge    : " << badgeForHours(hours) << "\n"
                  << "Milestones reached           : ";
        bool milestone = false;
        for (const int mark : {10, 50, 100, 250}) {
            if (hours >= mark) {
                std::cout << mark << "h ";
                milestone = true;
            }
        }
        std::cout << (milestone ? "\n" : "none yet\n");
    }

    void showMyCertificates() {
        util::printHeader("My Certificates");
        std::vector<const Certificate*> mine;
        for (const Certificate& c : store_.certificates) {
            if (c.volunteerId == currentUserId_) mine.push_back(&c);
        }
        if (mine.empty()) {
            std::cout << "You have no certificates yet.\n";
            return;
        }
        for (const Certificate* c : mine) std::cout << renderCertificate(*c) << "\n";

        if (!util::confirm("Export a certificate to a text file?")) return;
        const std::string code = util::toUpper(util::readRequired("Verification code: "));
        for (const Certificate* c : mine) {
            if (c->code != code) continue;
            const std::string folder = util::joinPath(store_.directory(), "certificates");
            util::makeDirs(folder);
            const std::string file = util::joinPath(folder, c->code + ".txt");
            std::ofstream out(file.c_str(), std::ios::trunc);
            if (!out) {
                std::cout << "  Could not create " << file << "\n";
                return;
            }
            out << renderCertificate(*c);
            std::cout << "Certificate saved to " << file << "\n";
            return;
        }
        std::cout << "  No certificate of yours has that code.\n";
    }

    void reportContent() {
        util::printHeader("Report a Profile or Opportunity");
        std::cout << "  1. Report a user profile\n  2. Report an opportunity\n  0. Cancel\n";
        const int type = util::readInt("Choose: ", 0, 2);
        if (type == 0) return;
        const int targetId = util::readInt("Target id: ", 1, 1000000);

        if (type == 1) {
            const User* u = findUser(targetId);
            if (!u) { std::cout << "  No such user.\n"; return; }
            if (u->id == currentUserId_) { std::cout << "  You cannot report yourself.\n"; return; }
        } else if (!findEvent(targetId)) {
            std::cout << "  No such opportunity.\n";
            return;
        }
        Report r;
        r.id = DataStore::nextId(store_.reports);
        r.reporterId = currentUserId_;
        r.targetType = (type == 1) ? ReportTarget::User : ReportTarget::Event;
        r.targetId = targetId;
        r.reason = util::readRequired("Reason: ");
        r.createdOn = util::today();
        store_.reports.push_back(r);
        logAction("Filed report #" + std::to_string(r.id));
        std::cout << "Report submitted. An administrator will review it.\n";
    }
    // =========================================================================
    //  NEW : training programmes & paid events (shown to volunteers in their portal)
    // =========================================================================
    Training* findTraining(int id) {
        for (Training& t : store_.trainings) if (t.id == id) return &t;
        return nullptr;
    }
    PaidEventInfo* findPaidInfo(int eventId) {
        for (PaidEventInfo& p : store_.paidEvents) if (p.eventId == eventId) return &p;
        return nullptr;
    }
    int enrolledCount(int trainingId) const {
        int n = 0;
        for (const TrainingEnrollment& en : store_.enrollments) if (en.trainingId == trainingId) ++n;
        return n;
    }

    void printTrainingRow(const Training& t) {
        int done = 0;
        for (const TrainingEnrollment& en : store_.enrollments) {
            if (en.trainingId == t.id && en.completed) ++done;
        }
        std::cout << "[" << t.id << "] " << t.title << " (" << t.category << ") | " << t.date << " | "
                  << t.durationHours << " h | " << (t.location.empty() ? std::string("-") : t.location)
                  << "\n     Enrolled: " << enrolledCount(t.id) << "/" << t.capacity << " | Completed: "
                  << done << " | Enrolment: " << (t.open ? "open" : "closed") << "\n";
    }

    void trainingAndPaidMenu() {
        while (true) {
            util::clearScreen();
            util::printHeader("Training Programmes & Paid Events");
            std::cout << "Volunteers who complete your training can apply for your PAID events.\n\n"
                         "  1. Create a training programme\n"
                         "  2. My trainings (enrolled volunteers, mark completed)\n"
                         "  3. Make one of my events a PAID event (or change / remove it)\n"
                         "  4. My paid events\n"
                         "  0. Back\n";
            const int choice = util::readInt("Choose: ", 0, 4);
            if (choice == 0) return;
            util::clearScreen();
            switch (choice) {
                case 1: createTraining(); break;
                case 2: manageTrainings(); break;
                case 3: setPaidEvent(); break;
                case 4: showMyPaidEvents(); break;
            }
            util::pause();
        }
    }

    void createTraining() {
        User& u = me();
        if (u.verification != Verification::Verified) {
            std::cout << "Your account is " << verificationName(u.verification)
                      << ". Only verified accounts can create training programmes.\n";
            return;
        }
        util::printHeader("Create Training Programme");
        Training t;
        t.organiserId = u.id;
        t.title = util::readRequired("Training title: ");
        std::cout << "Category:\n";
        t.category = chooseCategory();
        t.description = util::readLine("Description (optional): ");
        t.location = util::readLine("Location or 'Online' (optional): ");
        while (true) {
            t.date = util::readDate("Training date (YYYY-MM-DD): ");
            if (t.date >= util::today()) break;
            std::cout << "  The date cannot be in the past (today is " << util::today() << ").\n";
        }
        t.durationHours = util::readInt("Duration in hours (1-240): ", 1, 240);
        t.capacity = util::readInt("Number of seats (1-10000): ", 1, 10000);
        t.id = DataStore::nextId(store_.trainings);
        store_.trainings.push_back(t);
        logAction("Created training #" + std::to_string(t.id) + " " + t.title);
        std::cout << "Training created with id " << t.id << ". Volunteers can now enrol.\n";
    }

    void manageTrainings() {
        util::printHeader("My Training Programmes");
        std::vector<int> mine;
        for (const Training& t : store_.trainings) {
            if (t.organiserId != currentUserId_) continue;
            printTrainingRow(t);
            mine.push_back(t.id);
        }
        if (mine.empty()) {
            std::cout << "You have not created any training programme yet.\n";
            return;
        }
        const int id = util::readInt("\nTraining id to manage (0 = back): ", 0, 1000000);
        if (id == 0) return;
        if (std::find(mine.begin(), mine.end(), id) == mine.end()) {
            std::cout << "  That is not one of your trainings.\n";
            return;
        }
        while (true) {
            util::clearScreen();
            Training* t = findTraining(id);
            if (!t) return;
            util::printHeader("Training: " + t->title);
            printTrainingRow(*t);
            std::cout << "\nEnrolled volunteers:\n";
            bool any = false;
            for (const TrainingEnrollment& en : store_.enrollments) {
                if (en.trainingId != id) continue;
                any = true;
                std::cout << "  volunteer id " << en.volunteerId << " | " << userName(en.volunteerId)
                          << " | " << (en.completed ? "COMPLETED" : "enrolled") << "\n";
            }
            if (!any) std::cout << "  Nobody has enrolled yet.\n";
            std::cout << "\n  1. Mark one volunteer as completed\n"
                         "  2. Mark ALL enrolled volunteers as completed\n"
                         "  3. Open / close enrolment\n"
                         "  0. Back\n";
            const int choice = util::readInt("Choose: ", 0, 3);
            if (choice == 0) return;
            if (choice == 1) {
                const int vid = util::readInt("Volunteer id (0 = cancel): ", 0, 1000000);
                if (vid == 0) continue;
                bool done = false;
                for (TrainingEnrollment& en : store_.enrollments) {
                    if (en.trainingId == id && en.volunteerId == vid) {
                        en.completed = true;
                        done = true;
                    }
                }
                if (done) logAction("Marked volunteer #" + std::to_string(vid) + " completed training #" + std::to_string(id));
                std::cout << (done ? "Marked as completed. Paid events are now unlocked for this volunteer.\n"
                                   : "  That volunteer is not enrolled in this training.\n");
            } else if (choice == 2) {
                int changed = 0;
                for (TrainingEnrollment& en : store_.enrollments) {
                    if (en.trainingId == id && !en.completed) {
                        en.completed = true;
                        ++changed;
                    }
                }
                logAction("Completed all enrolments of training #" + std::to_string(id));
                std::cout << changed << " volunteer(s) marked as completed.\n";
            } else {
                t->open = !t->open;
                logAction("Changed enrolment state of training #" + std::to_string(id));
                std::cout << "Enrolment is now " << (t->open ? "OPEN" : "CLOSED") << ".\n";
            }
            util::pause();
        }
    }

    void setPaidEvent() {
        util::printHeader("Make an Event Paid");
        std::vector<int> mine;
        for (const Event& e : store_.events) {
            if (e.organiserId != currentUserId_ || e.status == EventStatus::Removed ||
                e.status == EventStatus::Completed)
                continue;
            std::cout << "[" << e.id << "] " << e.title << " | " << e.date << " | "
                      << (findPaidInfo(e.id) ? "PAID" : "free") << "\n";
            mine.push_back(e.id);
        }
        if (mine.empty()) {
            std::cout << "You have no active events. Create an event first.\n";
            return;
        }
        const int id = util::readInt("\nEvent id (0 = back): ", 0, 1000000);
        if (id == 0) return;
        if (std::find(mine.begin(), mine.end(), id) == mine.end()) {
            std::cout << "  That is not one of your active events.\n";
            return;
        }
        const int amount = util::readInt("Payment per volunteer in BDT (1-100000, 0 = make it free again): ", 0, 100000);
        if (amount == 0) {
            store_.paidEvents.erase(
                std::remove_if(store_.paidEvents.begin(), store_.paidEvents.end(),
                               [&](const PaidEventInfo& p) { return p.eventId == id; }),
                store_.paidEvents.end());
            logAction("Removed paid status of event #" + std::to_string(id));
            std::cout << "The event is a normal (free) event again.\n";
            return;
        }
        const bool required = util::confirm("Only volunteers who completed a training can apply?");
        PaidEventInfo* existing = findPaidInfo(id);
        if (existing) {
            existing->amount = amount;
            existing->trainingRequired = required;
        } else {
            PaidEventInfo p;
            p.eventId = id;
            p.amount = amount;
            p.trainingRequired = required;
            store_.paidEvents.push_back(p);
        }
        logAction("Set event #" + std::to_string(id) + " as paid (BDT " + std::to_string(amount) + ")");
        std::cout << "Event #" << id << " is now a PAID event (BDT " << amount << " per volunteer"
                  << (required ? ", training required" : ", open to all") << ").\n";
    }

    void showMyPaidEvents() {
        util::printHeader("My Paid Events");
        bool any = false;
        for (const Event& e : store_.events) {
            if (e.organiserId != currentUserId_) continue;
            const PaidEventInfo* p = findPaidInfo(e.id);
            if (!p) continue;
            any = true;
            std::cout << "[" << e.id << "] " << e.title << " | " << e.date << " | BDT " << p->amount
                      << " | " << (p->trainingRequired ? "training required" : "open to all")
                      << " | " << eventStatusName(e.status) << "\n";
        }
        if (!any) std::cout << "You have no paid events yet.\n";
    }

};

// =============================================================================
//  Program entry point
// =============================================================================
int main() {
    try {
        util::useInputSection("industry");  // reads input.txt sections when started with  < input.txt
        VolunteerHubApp app("data");
        app.run();
    } catch (const util::InputClosed&) {
        std::cout << "\nInput closed. All completed actions were already saved. Goodbye!\n";
    } catch (const std::exception& ex) {
        std::cerr << "Fatal error: " << ex.what() << "\n";
        return 1;
    }
    return 0;
}
