#pragma once
#include <vector>
#include "shroudtopia.h"
namespace framework {
using Host=ModContext;
using Info=ModMetaData;
using Plugin=Mod;
static_assert(sizeof(std::string)==32 && sizeof(Plugin)==16 && sizeof(Info)==168);
static_assert(_ITERATOR_DEBUG_LEVEL==0);
}
