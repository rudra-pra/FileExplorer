# Console File Explorer (C++)

Simple interactive console-based file explorer for Linux using C++17 `<filesystem>`.

## Features
- List directory contents (`ls`)
- Change directory (`cd`)
- Copy, move, delete files (`cp`, `mv`, `rm`, `rmr`)
- Create files/dirs (`touch`, `mkdir`)
- Recursive search by name (`find`)
- Show file metadata (`stat`)
- Change file permissions (`chmod`)
- Interactive shell

## Build
```bash
# from repository root
make
# or
g++ -std=c++17 -O2 -Wall src/main.cpp -o file-explorer
