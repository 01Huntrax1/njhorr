// A small formula evaluator for the LFO formula page: one expression of x (cycle phase 0..1), t (= 2 pi x), m (morph 0..1 over the frames of the table)
// and four parameters a, b, c, d (0..1). Operators + - * / % ^ (right associative), comparisons < > <= >= == != (give 1 or 0), unary minus,
// implicit multiplication after a number (2x, 3(x+1), 2pi), constants pi tau e, functions:
//   sin cos tan asin acos atan sinh cosh tanh exp ln log log2 sqrt cbrt abs sign floor ceil round fract saw tri sqr noise
//   atan2 min max pow mod step hypot   clamp mix smoothstep if(cond, a, b)
// saw / tri / sqr are the -1..1 waves of one period per unit (saw (x) = 2 fract (x) - 1), noise (u) a fixed pseudo random value per integer step of u.
// No JUCE dependency: native_ui/test/expr_test.cpp checks it on its own.
#pragma once
#include <memory>
#include <string>

namespace njo
{
    class Expr
    {
    public:
        Expr(); ~Expr(); Expr (Expr&&) noexcept; Expr& operator= (Expr&&) noexcept;
        bool compile (const std::string& text, std::string& error);        // false: error holds a short message ("unknown name 'foo' at 5")
        bool valid() const;
        // never returns NaN or infinity (those become 0); a, b, c, d are the four parameters
        double eval (double x, double m = 0.0, double a = 0.5, double b = 0.5, double c = 0.5, double d = 0.5) const;
        struct Impl; std::unique_ptr<Impl> impl;
    };
}
