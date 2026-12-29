// In die exe eingebettete Dateien: „app/…“ (Oberfläche) und „shader/<einstiegspunkt>“. Liste und Nummern erzeugt CMake.
#pragma once
#include <string>
#include <string_view>
std::string_view asset(const std::string &name);      // leer = unbekannt
