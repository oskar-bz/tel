@echo off
clang main.c tel.c tel_std.c -gfull -o d.exe -fsanitize=address -Wno-microsoft-enum-forward-reference
@echo on
