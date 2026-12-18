# CS2 Loader

GUI-лоадер DLL для CS2 (ManualMap).

## Сборка
Залить репозиторий на GitHub → Actions → `build` → артефакт `cs2-loader.exe`.
Или локально: `cl` из VS2022 x64 Native Tools Command Prompt.

## Использование
1. Запустить CS2, дойти до главного меню.
2. Запустить `cs2-loader.exe` от администратора.
3. Перетащить DLL в окно (или `...` → выбрать).
4. `LOAD`.

Лог пишется рядом с exe: `cs2-loader.log`.
