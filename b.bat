@echo off
clang main.c tel.c -gfull -o d.exe -fsanitize=address -Wno-microsoft-enum-forward-reference
@echo on
