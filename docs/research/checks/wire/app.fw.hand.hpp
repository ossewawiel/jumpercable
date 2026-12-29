template<> struct fw::meta<shop::Clock> { using deps=std::tuple<>; static constexpr auto routes(){ return std::tuple{}; } };
template<> struct fw::meta<shop::OrderRepository> { using deps=std::tuple<shop::Clock&>; static constexpr auto routes(){ return std::tuple{}; } };
template<> struct fw::meta<shop::OrderController> { using deps=std::tuple<shop::OrderRepository&>;
  static constexpr auto routes(){ return std::tuple{ fw::make_route("/orders/{id}","find",&shop::OrderController::find) }; } };
