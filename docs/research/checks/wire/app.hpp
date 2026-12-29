#pragma once
#include "fw.hpp"
namespace shop {
struct FW_COMPONENT Clock { int now() const { return 42; } };
class FW_COMPONENT OrderRepository { Clock& c_; public: explicit OrderRepository(Clock& c):c_(c){} std::string load(int id){ return "order#"+std::to_string(id)+"@"+std::to_string(c_.now()); } };
class FW_COMPONENT OrderController {
  OrderRepository& r_; 
public:
  explicit OrderController(OrderRepository& r):r_(r){}
  FW_GET("/orders/{id}") std::string find(int id){ return r_.load(id); }
  FW_GET("/orders/{id}/tag") std::string tag(int id){ return "tag"+std::to_string(id); }
  int helper(int x){ return x; }
};
}
