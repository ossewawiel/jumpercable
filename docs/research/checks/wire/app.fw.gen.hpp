#pragma once
// GENERATED - do not edit
namespace shop::fw_gen_ { using Clock_deps = std::tuple<>; }
template<> struct fw::meta<::shop::Clock> {
  using deps = ::shop::fw_gen_::Clock_deps;
  static constexpr auto routes(){ return std::tuple{}; }
};
namespace shop::fw_gen_ { using OrderRepository_deps = std::tuple<Clock &>; }
template<> struct fw::meta<::shop::OrderRepository> {
  using deps = ::shop::fw_gen_::OrderRepository_deps;
  static constexpr auto routes(){ return std::tuple{}; }
};
namespace shop::fw_gen_ { using OrderController_deps = std::tuple<OrderRepository &>; }
template<> struct fw::meta<::shop::OrderController> {
  using deps = ::shop::fw_gen_::OrderController_deps;
  static constexpr auto routes(){ return std::tuple{
    fw::make_route("/orders/{id}", "find", &::shop::OrderController::find), 
    fw::make_route("/orders/{id}/tag", "tag", &::shop::OrderController::tag)}; }
};
