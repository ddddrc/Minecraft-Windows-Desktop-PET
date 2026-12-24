
#pragma once
#include "furnace.h"
#include <string>

namespace sessioncodec {


std::string EncodeFurnaceRow(int band, int col, int row, const furnace::State& fs);


bool DecodeFurnaceRow(const std::string& line, furnace::State& out, int& band, int& col, int& row);

}   
