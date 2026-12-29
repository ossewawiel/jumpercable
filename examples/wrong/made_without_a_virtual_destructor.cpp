// expect: jumper: the function returns a std::unique_ptr to a derived class
#include <jumper/container/container.hpp>

#include <memory>

class Shape {
public:
    virtual double area() const = 0;
};
class Square : public Shape {
public:
    double area() const override { return 1; }
};

void shapes(jumper::Registry& app) {
    app.add<Shape>(jumper::deps<>{}, [] { return std::make_unique<Square>(); }); // wrong
}
