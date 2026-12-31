// SPDX-License-Identifier: MIT

#include "i18n.hpp"

#include <map>

namespace om {

namespace {

bool spanish = false;

const std::map<std::string, std::string> words = {
    {"ARCADE", "ARCADE"},
    {"VS MODE", "MODO VS"},
    {"TEAM ARCADE", "ARCADE EQUIPO"},
    {"TEAM VS", "VS EQUIPO"},
    {"TEAM CO-OP", "COOPERATIVO"},
    {"SURVIVAL", "SUPERVIVENCIA"},
    {"SURVIVAL CO-OP", "SUPERV. COOP"},
    {"TRAINING", "ENTRENAMIENTO"},
    {"WATCH", "VER PELEA"},
    {"EDITOR", "EDITOR"},
    {"OPTIONS", "AJUSTES"},
    {"EXIT", "SALIR"},
    {"Difficulty", "Dificultad"},
    {"Time Limit", "Tiempo"},
    {"Rounds", "Rondas"},
    {"Master Volume", "Volumen"},
    {"Music Volume", "Musica"},
    {"Language", "Idioma"},
    {"Key Config P1", "Teclas J1"},
    {"Key Config P2", "Teclas J2"},
    {"Mods", "Mods"},
    {"Experimental", "Experimental"},
    {"Return to Main Menu", "Menu principal"},
    {"None", "Sin limite"},
    {"On", "Si"},
    {"Off", "No"},
    {"Not built", "No incluido"},
    {"EXPERIMENTAL", "EXPERIMENTAL"},
    {"Activate HD Mod", "Activar mod HD"},
    {"Activate Lua", "Activar Lua"},
    {"Renderer", "Render"},
    {"Classic", "Clasico"},
    {"Roster Columns", "Columnas"},
    {"Roster Rows", "Filas"},
    {"Theme", "Tema"},
    {"Back", "Volver"},
    {"Default", "Por defecto"},
    {"KEYS P1", "TECLAS J1"},
    {"KEYS P2", "TECLAS J2"},
    {"Up", "Arriba"},
    {"Down", "Abajo"},
    {"Left", "Izquierda"},
    {"Right", "Derecha"},
    {"Start", "Start"},
    {"MODS", "MODS"},
    {"Blocked", "Bloqueado"},
    {"Unknown", "Desconocido"},
    {"By: ", "De: "},
    {"Requires: ", "Requiere: "},
    {"Missing: ", "Falta: "},
    {"Notes: ", "Notas: "},
    {"No mods in data/mods", "No hay mods en data/mods"},
    {"Turn on Activate Lua to run mods", "Activa Lua para usar mods"},
    {"This build has no Lua", "Esta version no trae Lua"},
    {"Stage: Random", "Escenario: al azar"},
    {"Stage ", "Escenario "},
    {"COULD NOT LOAD", "NO SE PUDO CARGAR"},
    {"TEAM MODE", "MODO EQUIPO"},
    {"Single", "Solo"},
    {"Simul", "A la vez"},
    {"Turns", "Turnos"},
    {"Round %i", "Ronda %i"},
    {"FIGHT!", "PELEA!"},
    {"TIME OVER", "SE ACABO"},
    {"DOUBLE K.O.", "DOBLE K.O."},
    {"Draw Game", "Empate"},
    {"%s Wins", "Gana %s"},
    {"CHARACTER EDITOR", "EDITOR"},
    {"Name", "Nombre"},
    {"Author", "Autor"},
    {"Description", "Descripcion"},
    {"Life", "Vida"},
    {"Power", "Poder"},
    {"Attack", "Ataque"},
    {"Defence", "Defensa"},
    {"Width %", "Ancho %"},
    {"Height %", "Alto %"},
    {"Save", "Guardar"},
    {"Open full editor", "Editor completo"},
    {"Saved", "Guardado"},
    {"Could not save", "No se pudo guardar"},
    {"Full editor not found. Build with -DOM_EDITOR=ON", "Falta el editor: -DOM_EDITOR=ON"},
    {"Opened the full editor", "Editor completo abierto"},
    {"Type, then press Enter", "Escribe y pulsa Enter"},
    {"Left and right change a value", "Izq. y der. cambian el valor"},
};

}

void setLanguage(const std::string& language) { spanish = language == "es"; }

std::string tr(const std::string& text) {
    if (!spanish) return text;
    auto it = words.find(text);
    return it == words.end() ? text : it->second;
}

}
