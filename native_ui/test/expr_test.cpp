// Formula evaluator of the LFO formula page (NjoExpr): values, precedence, implicit multiplication, errors, safety.   g++ -std=c++17 native_ui/test/expr_test.cpp native_ui/NjoExpr.cpp
#include "../NjoExpr.h"
#include <cmath>
#include <cstdio>
using namespace njo;
static int fails = 0;
#define CHECK(c) do { if (! (c)) { std::printf ("FAIL line %d: %s\n", __LINE__, #c); ++fails; } } while (0)
static double ev (const char* f, double x = 0, double m = 0, double a = 0.5, double b = 0.5, double c = 0.5, double d = 0.5)
{ Expr e; std::string err; if (! e.compile (f, err)) { std::printf ("compile error '%s': %s\n", f, err.c_str()); ++fails; return 0; } return e.eval (x, m, a, b, c, d); }
static bool bad (const char* f, const char* part = nullptr) { Expr e; std::string err; bool ok = e.compile (f, err); if (ok) return false; return part == nullptr || err.find (part) != std::string::npos; }
static bool near (double a, double b, double t = 1e-9) { return std::abs (a - b) < t; }
int main()
{
    CHECK (near (ev ("1+2*3"), 7)); CHECK (near (ev ("(1+2)*3"), 9)); CHECK (near (ev ("2^3^2"), 512)); CHECK (near (ev ("-2^2"), -4)); CHECK (near (ev ("2^-1"), 0.5));
    CHECK (near (ev ("10-4-3"), 3)); CHECK (near (ev ("8/4/2"), 1)); CHECK (near (ev ("7%4"), 3)); CHECK (near (ev ("-1%4"), 3)); CHECK (near (ev ("1.5e1"), 15));
    CHECK (near (ev ("sin(t)", 0.25), 1)); CHECK (near (ev ("sin(tau*x)", 0.25), 1)); CHECK (near (ev ("cos(pi*x)", 1), -1)); CHECK (near (ev ("x*x", 0.5), 0.25));
    CHECK (near (ev ("2x", 0.25), 0.5)); CHECK (near (ev ("2pi"), 2 * 3.14159265358979323846)); CHECK (near (ev ("3(x+1)", 1), 6)); CHECK (near (ev ("2sin(t)", 0.25), 2)); CHECK (near (ev ("2x^2", 0.5), 0.5));
    CHECK (near (ev ("a", 0, 0, 0.1, 0.2, 0.3, 0.4), 0.1)); CHECK (near (ev ("b", 0, 0, 0.1, 0.2, 0.3, 0.4), 0.2)); CHECK (near (ev ("c", 0, 0, 0.1, 0.2, 0.3, 0.4), 0.3)); CHECK (near (ev ("d", 0, 0, 0.1, 0.2, 0.3, 0.4), 0.4));
    CHECK (near (ev ("m", 0, 0.75), 0.75)); CHECK (near (ev ("e"), std::exp (1.0)));
    CHECK (near (ev ("saw(x)", 0.25), -0.5)); CHECK (near (ev ("tri(x)", 0.25), 0)); CHECK (near (ev ("tri(x)", 0.5), 1)); CHECK (near (ev ("sqr(x)", 0.25), 1)); CHECK (near (ev ("sqr(x)", 0.75), -1));
    CHECK (near (ev ("abs(-3)"), 3)); CHECK (near (ev ("sign(-3)"), -1)); CHECK (near (ev ("floor(1.7)"), 1)); CHECK (near (ev ("ceil(1.2)"), 2)); CHECK (near (ev ("round(2.5)"), 3)); CHECK (near (ev ("fract(1.25)"), 0.25));
    CHECK (near (ev ("min(2,3)"), 2)); CHECK (near (ev ("max(2,3)"), 3)); CHECK (near (ev ("pow(2,10)"), 1024)); CHECK (near (ev ("mod(7,4)"), 3)); CHECK (near (ev ("atan2(1,1)"), 3.14159265358979323846 / 4));
    CHECK (near (ev ("smoothstep(1,0,0.25)"), 0.84375)); CHECK (near (ev ("clamp(5,0,1)"), 1)); CHECK (near (ev ("clamp(-5,0,1)"), 0)); CHECK (near (ev ("clamp(0.3,0,1)"), 0.3)); CHECK (near (ev ("mix(0,10,0.25)"), 2.5)); CHECK (near (ev ("smoothstep(0,1,0.5)"), 0.5)); CHECK (near (ev ("step(0.5,0.7)"), 1));
    CHECK (near (ev ("if(x<0.5,1,-1)", 0.2), 1)); CHECK (near (ev ("if(x<0.5,1,-1)", 0.8), -1)); CHECK (near (ev ("(x>=0.5)+(x<=0.5)", 0.5), 2)); CHECK (near (ev ("1==1"), 1)); CHECK (near (ev ("1!=1"), 0));
    CHECK (near (ev ("hypot(3,4)"), 5)); CHECK (near (ev ("sqrt(16)"), 4)); CHECK (near (ev ("ln(e)"), 1)); CHECK (near (ev ("log(1000)"), 3)); CHECK (near (ev ("log2(8)"), 3)); CHECK (near (ev ("cbrt(-8)"), -2)); CHECK (near (ev ("tanh(100)"), 1));
    CHECK (near (ev ("noise(3.2)"), ev ("noise(3.9)"))); CHECK (std::abs (ev ("noise(1)")) <= 1.0 && std::abs (ev ("noise(2)")) <= 1.0); CHECK (ev ("noise(1)") != ev ("noise(2)"));
    CHECK (near (ev ("  sin ( t ) "  , 0.25), 1)); CHECK (near (ev ("SIN(T)" , 0.25) , 1));
    // safety: never NaN / inf
    CHECK (ev ("1/0") == 0); CHECK (ev ("sqrt(-1)") == 0); CHECK (ev ("ln(0)") == 0); CHECK (ev ("0^-1") == 0); CHECK (std::isfinite (ev ("exp(1000)"))); CHECK (std::isfinite (ev ("tan(pi/2)"))); CHECK (std::isfinite (ev ("(-8)^0.5")));
    CHECK (std::isfinite (ev ("sinh(1000)"))); CHECK (ev ("asin(5)") == ev ("asin(1)"));
    // errors
    CHECK (bad ("")); CHECK (bad ("   ")); CHECK (bad ("1+")); CHECK (bad ("(1+2")); CHECK (bad ("1+2)")); CHECK (bad ("foo", "unknown name 'foo'")); CHECK (bad ("foo(1)", "unknown function 'foo'"));
    CHECK (bad ("sin(1,2)", "needs 1 argument")); CHECK (bad ("min(1)", "needs 2 arguments")); CHECK (bad ("x y")); CHECK (bad ("sin(t) @ 3")); CHECK (bad ("1 2")); CHECK (bad ("2x3"));
    // a recompiled expression replaces the old one; a failed compile leaves it invalid
    { Expr e; std::string err; CHECK (e.compile ("x", err) && e.valid()); CHECK (! e.compile ("x +", err) && ! e.valid() && e.eval (0.5) == 0.0); CHECK (e.compile ("x*2", err) && near (e.eval (0.25), 0.5)); }
    // typical formulas
    CHECK (near (ev ("sin(t)+sin(3t)/3", 0.25), 1 - 1.0 / 3.0)); CHECK (near (ev ("exp(-4x)*cos(6t)", 0), 1)); CHECK (near (ev ("sin(t + a*sin(2t))", 0.25, 0, 0, 0), 1.0));
    if (! fails) std::printf ("ALL OK\n");
    return fails ? 1 : 0;
}
