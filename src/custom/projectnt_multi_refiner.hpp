// Project NT: raffinazione automatica, NPC in npc/custom/projectnt/raffina.txt.
#pragma once

#include <string>
#include "common/cbasetypes.hpp"

class map_session_data;

namespace projectnt::raffina {

int32 apri(map_session_data& sd, int32 npc);
std::string voce(map_session_data& sd, int32 indice);
std::string livelli(map_session_data& sd, int32 indice);
bool rischio(map_session_data& sd, bool tutte);
int32 preventivo(map_session_data& sd, int32 indice, int32 livello, bool tutte);
std::string conferma(map_session_data& sd, bool tutte);
void ricevi(map_session_data& sd, uint16 tipo, const void* dati, size_t n);

} // namespace projectnt::raffina
