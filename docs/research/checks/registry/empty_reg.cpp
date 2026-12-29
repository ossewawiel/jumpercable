#include "reg.hpp"
int main(){ rg::registry r; auto e=r.check(); if(!e.empty()) return 2; r.build(); std::printf("%d\n",0); return 0; }
