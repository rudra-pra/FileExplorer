// file-explorer/src/main.cpp
// Compile with: g++ -std=c++17 -O2 -Wall src/main.cpp -o file-explorer
// (if using older g++ might need -lstdc++fs)

#include <iostream>
#include <string>
#include <vector>
#include <sstream>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <sys/stat.h>
#include <pwd.h>
#include <grp.h>
#include <unistd.h>
#include <cstdio>
#include <cerrno>

namespace fs = std::filesystem;

static void print_help() {
    std::cout <<
    "Commands:\n"
    "  ls [path]                - list files in current dir or path\n"
    "  cd <path>                - change directory\n"
    "  pwd                      - print current directory\n"
    "  cp <src> <dst>           - copy file (dst can be dir)\n"
    "  mv <src> <dst>           - move/rename\n"
    "  rm <path>                - remove file or empty directory\n"
    "  rmr <path>               - remove recursively (dangerous)\n"
    "  touch <path>             - create empty file or update mtime\n"
    "  mkdir <path>             - create directory (recursive)\n"
    "  find <name>              - find files whose name contains <name> (recursive)\n"
    "  stat <path>              - show file metadata\n"
    "  chmod <octal> <path>     - change permissions (e.g. chmod 755 file)\n"
    "  help                     - show this help\n"
    "  exit                     - quit\n";
}

static void list_dir(const fs::path &p) {
    std::error_code ec;
    if (!fs::exists(p, ec)) {
        std::cerr << "Path does not exist: " << p << '\n';
        return;
    }
    if (!fs::is_directory(p, ec)) {
        std::cerr << "Not a directory: " << p << '\n';
        return;
    }

    std::cout << std::left << std::setw(30) << "Name" 
              << std::setw(10) << "Type" 
              << std::setw(12) << "Size" 
              << "Permissions\n";
    for (const auto& entry : fs::directory_iterator(p, ec)) {
        if (ec) { std::cerr << "Read error: " << ec.message() << '\n'; return; }
        auto fp = entry.path();
        std::string name = fp.filename().string();
        std::string type = entry.is_directory() ? "DIR" :
                           entry.is_regular_file() ? "FILE" :
                           entry.is_symlink() ? "SYMLINK" : "OTHER";
        uintmax_t size = 0;
        if (entry.is_regular_file()) {
            std::error_code ec2;
            size = fs::file_size(fp, ec2);
            if (ec2) size = 0;
        }
        std::string perm = (fs::status(fp).permissions() & fs::perms::owner_read) ? "r" : "-";
        perm += (fs::status(fp).permissions() & fs::perms::owner_write) ? "w" : "-";
        perm += (fs::status(fp).permissions() & fs::perms::owner_exec) ? "x" : "-";
        std::cout << std::left << std::setw(30) << name << std::setw(10) << type << std::setw(12) << size << perm << '\n';
    }
}

static bool cmd_cd(fs::path &cwd, const std::string &arg) {
    fs::path p = (fs::path(arg).is_absolute()) ? fs::path(arg) : cwd / arg;
    std::error_code ec;
    p = fs::canonical(p, ec);
    if (ec) {
        std::cerr << "cd: " << ec.message() << '\n';
        return false;
    }
    if (!fs::is_directory(p, ec)) {
        std::cerr << "cd: not a directory: " << p << '\n';
        return false;
    }
    cwd = p;
    return true;
}

static bool cmd_cp(const fs::path &src, const fs::path &dst) {
    std::error_code ec;
    if (!fs::exists(src, ec)) { std::cerr << "cp: source not found\n"; return false; }
    fs::path dest = dst;
    if (fs::is_directory(dst, ec)) dest /= src.filename();
    fs::copy_file(src, dest, fs::copy_options::overwrite_existing, ec);
    if (ec) { std::cerr << "cp error: " << ec.message() << '\n'; return false; }
    return true;
}

static bool cmd_mv(const fs::path &src, const fs::path &dst) {
    std::error_code ec;
    fs::path dest = dst;
    if (fs::is_directory(dst, ec)) dest /= src.filename();
    fs::rename(src, dest, ec);
    if (ec) { // try copy+remove as fallback
        if (fs::exists(src) && fs::is_regular_file(src)) {
            if (!cmd_cp(src, dest)) return false;
            fs::remove(src, ec);
            if (ec) { std::cerr << "mv cleanup error: " << ec.message() << '\n'; }
            return true;
        }
        std::cerr << "mv error: " << ec.message() << '\n';
        return false;
    }
    return true;
}

static bool cmd_rm(const fs::path &p, bool recursive=false) {
    std::error_code ec;
    if (!fs::exists(p, ec)) { std::cerr << "rm: not found\n"; return false; }
    if (recursive) {
        fs::remove_all(p, ec);
        if (ec) { std::cerr << "rmr error: " << ec.message() << '\n'; return false; }
    } else {
        if (fs::is_directory(p, ec)) {
            fs::remove(p, ec); // will fail if not empty
            if (ec) { std::cerr << "rm error: " << ec.message() << '\n'; return false; }
        } else {
            fs::remove(p, ec);
            if (ec) { std::cerr << "rm error: " << ec.message() << '\n'; return false; }
        }
    }
    return true;
}

static bool cmd_touch(const fs::path &p) {
    std::error_code ec;
    if (!fs::exists(p, ec)) {
        std::ofstream ofs(p);
        if (!ofs) { std::cerr << "touch: failed to create file\n"; return false; }
        ofs.close();
        return true;
    } else {
        // update mtime
        auto now = std::chrono::file_clock::now();
        fs::last_write_time(p, now, ec);
        if (ec) { std::cerr << "touch: failed to update time\n"; return false; }
        return true;
    }
}

static bool cmd_mkdir(const fs::path &p) {
    std::error_code ec;
    fs::create_directories(p, ec);
    if (ec) { std::cerr << "mkdir error: " << ec.message() << '\n'; return false; }
    return true;
}

static void cmd_find(const fs::path &root, const std::string &pattern) {
    std::error_code ec;
    for (auto it = fs::recursive_directory_iterator(root, ec); it != fs::recursive_directory_iterator(); ++it) {
        if (ec) { std::cerr << "find error: " << ec.message() << '\n'; return; }
        auto name = it->path().filename().string();
        if (name.find(pattern) != std::string::npos) {
            std::cout << it->path().string() << '\n';
        }
    }
}

static void print_stat(const fs::path &p) {
    struct stat st;
    if (stat(p.c_str(), &st) != 0) {
        std::perror("stat");
        return;
    }
    struct passwd *pw = getpwuid(st.st_uid);
    struct group  *gr = getgrgid(st.st_gid);
    std::cout << "Path: " << p << '\n';
    std::cout << "Size: " << st.st_size << " bytes\n";
    std::cout << "UID: " << st.st_uid << " (" << (pw?pw->pw_name:"?") << ")\n";
    std::cout << "GID: " << st.st_gid << " (" << (gr?gr->gr_name:"?") << ")\n";
    std::cout << "Permissions: " << std::oct << (st.st_mode & 0777) << std::dec << '\n';
    std::cout << "Last modified (epoch): " << st.st_mtime << '\n';
}

static bool cmd_chmod(const std::string &mode_str, const fs::path &p) {
    std::error_code ec;
    // parse octal
    int mode = 0;
    try {
        mode = std::stoi(mode_str, nullptr, 8);
    } catch (...) {
        std::cerr << "chmod: invalid mode\n";
        return false;
    }
    fs::perms newp = static_cast<fs::perms>(mode & 0777);
    // filesystem::permissions uses bitmask flags rather than octal easily; we'll map manually:
    fs::perms perms = fs::perms::none;
    if (mode & 0400) perms |= fs::perms::owner_read;
    if (mode & 0200) perms |= fs::perms::owner_write;
    if (mode & 0100) perms |= fs::perms::owner_exec;
    if (mode & 0040) perms |= fs::perms::group_read;
    if (mode & 0020) perms |= fs::perms::group_write;
    if (mode & 0010) perms |= fs::perms::group_exec;
    if (mode & 0004) perms |= fs::perms::others_read;
    if (mode & 0002) perms |= fs::perms::others_write;
    if (mode & 0001) perms |= fs::perms::others_exec;

    fs::permissions(p, perms, ec);
    if (ec) { std::cerr << "chmod error: " << ec.message() << '\n'; return false; }
    return true;
}

static std::vector<std::string> split_args(const std::string &line) {
    std::istringstream iss(line);
    std::vector<std::string> out;
    std::string token;
    while (iss >> token) out.push_back(token);
    return out;
}

int main() {
    fs::path cwd = fs::current_path();
    std::string line;
    print_help();

    while (true) {
        std::cout << cwd.string() << " $ ";
        if (!std::getline(std::cin, line)) break;
        auto args = split_args(line);
        if (args.empty()) continue;
        const std::string &cmd = args[0];

        if (cmd == "help") print_help();
        else if (cmd == "ls") {
            if (args.size() == 1) list_dir(cwd);
            else list_dir((fs::path(args[1]).is_absolute()) ? fs::path(args[1]) : cwd / args[1]);
        }
        else if (cmd == "pwd") std::cout << cwd << '\n';
        else if (cmd == "cd") {
            if (args.size() < 2) { std::cerr << "cd: missing operand\n"; continue; }
            if (cmd_cd(cwd, args[1])) { /* success */ }
        }
        else if (cmd == "cp") {
            if (args.size() < 3) { std::cerr << "cp: missing operand\n"; continue; }
            fs::path s = fs::path(args[1]).is_absolute() ? fs::path(args[1]) : cwd / args[1];
            fs::path d = fs::path(args[2]).is_absolute() ? fs::path(args[2]) : cwd / args[2];
            cmd_cp(s, d);
        }
        else if (cmd == "mv") {
            if (args.size() < 3) { std::cerr << "mv: missing operand\n"; continue; }
            fs::path s = fs::path(args[1]).is_absolute() ? fs::path(args[1]) : cwd / args[1];
            fs::path d = fs::path(args[2]).is_absolute() ? fs::path(args[2]) : cwd / args[2];
            cmd_mv(s, d);
        }
        else if (cmd == "rm" || cmd == "rmr") {
            if (args.size() < 2) { std::cerr << "rm: missing operand\n"; continue; }
            fs::path p = fs::path(args[1]).is_absolute() ? fs::path(args[1]) : cwd / args[1];
            bool rec = (cmd == "rmr");
            cmd_rm(p, rec);
        }
        else if (cmd == "touch") {
            if (args.size() < 2) { std::cerr << "touch: missing operand\n"; continue; }
            fs::path p = fs::path(args[1]).is_absolute() ? fs::path(args[1]) : cwd / args[1];
            cmd_touch(p);
        }
        else if (cmd == "mkdir") {
            if (args.size() < 2) { std::cerr << "mkdir: missing operand\n"; continue; }
            fs::path p = fs::path(args[1]).is_absolute() ? fs::path(args[1]) : cwd / args[1];
            cmd_mkdir(p);
        }
        else if (cmd == "find") {
            if (args.size() < 2) { std::cerr << "find: missing operand\n"; continue; }
            cmd_find(cwd, args[1]);
        }
        else if (cmd == "stat") {
            if (args.size() < 2) { std::cerr << "stat: missing operand\n"; continue; }
            fs::path p = fs::path(args[1]).is_absolute() ? fs::path(args[1]) : cwd / args[1];
            print_stat(p);
        }
        else if (cmd == "chmod") {
            if (args.size() < 3) { std::cerr << "chmod: missing operand\n"; continue; }
            fs::path p = fs::path(args[2]).is_absolute() ? fs::path(args[2]) : cwd / args[2];
            cmd_chmod(args[1], p);
        }
        else if (cmd == "exit") break;
        else {
            std::cout << "Unknown command: " << cmd << " (type help)\n";
        }
    }

    std::cout << "Goodbye.\n";
    return 0;
}
