#include "NjoExpr.h"
#include <cmath>
#include <cstring>
#include <vector>

namespace njo
{
    namespace
    {
        constexpr double kPi = 3.14159265358979323846;
        enum Op { Num, Var, Neg, Add, Sub, Mul, Div, Mod, Pow, Lt, Gt, Le, Ge, Eq, Ne, Fn };
        struct Node { Op op = Num; double v = 0; int a = -1, b = -1, c = -1; int fn = 0; };
        struct Fdef { const char* name; int args; };
        enum { F_SIN, F_COS, F_TAN, F_ASIN, F_ACOS, F_ATAN, F_SINH, F_COSH, F_TANH, F_EXP, F_LN, F_LOG, F_LOG2, F_SQRT, F_CBRT, F_ABS, F_SIGN, F_FLOOR, F_CEIL, F_ROUND, F_FRACT,
               F_SAW, F_TRI, F_SQR, F_NOISE, F_ATAN2, F_MIN, F_MAX, F_POW, F_MODF, F_STEP, F_HYPOT, F_CLAMP, F_MIX, F_SMOOTH, F_IF };
        const Fdef kFn[] = { {"sin",1},{"cos",1},{"tan",1},{"asin",1},{"acos",1},{"atan",1},{"sinh",1},{"cosh",1},{"tanh",1},{"exp",1},{"ln",1},{"log",1},{"log2",1},{"sqrt",1},{"cbrt",1},
                             {"abs",1},{"sign",1},{"floor",1},{"ceil",1},{"round",1},{"fract",1},{"saw",1},{"tri",1},{"sqr",1},{"noise",1},{"atan2",2},{"min",2},{"max",2},{"pow",2},
                             {"mod",2},{"step",2},{"hypot",2},{"clamp",3},{"mix",3},{"smoothstep",3},{"if",3} };
        double fractf (double v) { return v - std::floor (v); }
        double hashNoise (double u)
        {
            auto n = (unsigned long long) (long long) std::floor (u); n = n * 6364136223846793005ULL + 1442695040888963407ULL; n ^= n >> 29; n *= 0xbf58476d1ce4e5b9ULL; n ^= n >> 32;
            return (double) (n & 0xffffff) / (double) 0x7fffff - 1.0;
        }
    }

    struct Expr::Impl
    {
        std::vector<Node> n; int root = -1;
        // parser state
        const char* s = nullptr; const char* begin = nullptr; std::string err;
        void skip() { while (*s == ' ' || *s == '\t' || *s == '\n') ++s; }
        int add (Node nd) { n.push_back (nd); return (int) n.size() - 1; }
        bool fail (const std::string& m) { if (err.empty()) err = m + " at " + std::to_string ((int) (s - begin) + 1); return false; }
        // precedence: comparison < additive < multiplicative < unary minus < power < primary
        int parseCmp()
        {
            int l = parseAdd(); if (l < 0) return -1;
            for (;;)
            {
                skip(); Op op;
                if (s[0] == '<' && s[1] == '=') { op = Le; s += 2; } else if (s[0] == '>' && s[1] == '=') { op = Ge; s += 2; }
                else if (s[0] == '=' && s[1] == '=') { op = Eq; s += 2; } else if (s[0] == '!' && s[1] == '=') { op = Ne; s += 2; }
                else if (s[0] == '<') { op = Lt; ++s; } else if (s[0] == '>') { op = Gt; ++s; } else return l;
                int r = parseAdd(); if (r < 0) return -1; Node nd; nd.op = op; nd.a = l; nd.b = r; l = add (nd);
            }
        }
        int parseAdd()
        {
            int l = parseMul(); if (l < 0) return -1;
            for (;;) { skip(); if (*s != '+' && *s != '-') return l; Op op = *s == '+' ? Add : Sub; ++s; int r = parseMul(); if (r < 0) return -1; Node nd; nd.op = op; nd.a = l; nd.b = r; l = add (nd); }
        }
        int parseMul()
        {
            int l = parseUnary(); if (l < 0) return -1;
            for (;;) { skip(); if (*s != '*' && *s != '/' && *s != '%') return l; Op op = *s == '*' ? Mul : (*s == '/' ? Div : Mod); ++s; int r = parseUnary(); if (r < 0) return -1; Node nd; nd.op = op; nd.a = l; nd.b = r; l = add (nd); }
        }
        int parseUnary()
        {
            skip();
            if (*s == '-') { ++s; int a = parseUnary(); if (a < 0) return -1; Node nd; nd.op = Neg; nd.a = a; return add (nd); }
            if (*s == '+') { ++s; return parseUnary(); }
            return parsePow();
        }
        int parsePow()
        {
            int l = parsePrimary(); if (l < 0) return -1;
            skip();
            if (*s == '^') { ++s; int r = parseUnary(); if (r < 0) return -1; Node nd; nd.op = Pow; nd.a = l; nd.b = r; return add (nd); }   // right associative, 2^-1 works
            return l;
        }
        bool implicitNext() { skip(); return std::isalpha ((unsigned char) *s) || *s == '(' || *s == '_'; }
        int parsePrimary()
        {
            skip();
            if (*s == '(') { ++s; int e = parseCmp(); if (e < 0) return -1; skip(); if (*s != ')') { fail ("missing )"); return -1; } ++s; return e; }
            if (std::isdigit ((unsigned char) *s) || (*s == '.' && std::isdigit ((unsigned char) s[1])))
            {
                char* end = nullptr; double v = std::strtod (s, &end); s = end;
                Node nd; nd.op = Num; nd.v = v; int num = add (nd);
                if (implicitNext()) { int r = parsePow(); if (r < 0) return -1; Node m; m.op = Mul; m.a = num; m.b = r; return add (m); }   // 2x, 2pi, 3(x+1), 2sin(t)
                return num;
            }
            if (std::isalpha ((unsigned char) *s) || *s == '_')
            {
                const char* st = s; while (std::isalnum ((unsigned char) *s) || *s == '_') ++s; std::string id (st, s); for (auto& ch : id) ch = (char) std::tolower ((unsigned char) ch);   // names are not case sensitive
                skip();
                if (*s == '(')
                {
                    int fi = -1; for (int k = 0; k < (int) (sizeof (kFn) / sizeof (kFn[0])); ++k) if (id == kFn[k].name) fi = k;
                    if (fi < 0) { s = st; fail ("unknown function '" + id + "'"); return -1; }
                    ++s; int args[3] = { -1, -1, -1 }; int na = 0;
                    skip();
                    if (*s != ')')
                        for (;;)
                        {
                            if (na >= 3) { fail ("too many arguments"); return -1; }
                            int e = parseCmp(); if (e < 0) return -1; args[na++] = e; skip();
                            if (*s == ',') { ++s; continue; } if (*s == ')') break; fail ("missing )"); return -1;
                        }
                    ++s;
                    if (na != kFn[fi].args) { fail (id + " needs " + std::to_string (kFn[fi].args) + " argument" + (kFn[fi].args > 1 ? "s" : "")); return -1; }
                    Node nd; nd.op = Fn; nd.fn = fi; nd.a = args[0]; nd.b = args[1]; nd.c = args[2]; return add (nd);
                }
                Node nd; nd.op = Num;
                if (id == "pi") nd.v = kPi; else if (id == "tau") nd.v = 2 * kPi; else if (id == "e") nd.v = std::exp (1.0);
                else if (id.size() == 1 && (id[0] == 'x' || id[0] == 't' || id[0] == 'm' || (id[0] >= 'a' && id[0] <= 'd'))) { nd.op = Var; nd.fn = id[0]; }
                else { s = st; fail ("unknown name '" + id + "'"); return -1; }
                return add (nd);   // only a number may be followed by a name or a bracket (2x), "x y" is an error
            }
            fail (*s ? std::string ("unexpected '") + *s + "'" : std::string ("incomplete formula")); return -1;
        }

        double ev (int i, const double* V) const
        {
            const Node& nd = n[(size_t) i];
            switch (nd.op)
            {
                case Num: return nd.v;
                case Var: return V[nd.fn == 'x' ? 0 : nd.fn == 't' ? 1 : nd.fn == 'm' ? 2 : 3 + (nd.fn - 'a')];
                case Neg: return -ev (nd.a, V);
                case Add: return ev (nd.a, V) + ev (nd.b, V);
                case Sub: return ev (nd.a, V) - ev (nd.b, V);
                case Mul: return ev (nd.a, V) * ev (nd.b, V);
                case Div: { double d = ev (nd.b, V); return std::abs (d) < 1e-12 ? 0.0 : ev (nd.a, V) / d; }
                case Mod: { double d = ev (nd.b, V); double a = ev (nd.a, V); return std::abs (d) < 1e-12 ? 0.0 : a - d * std::floor (a / d); }
                case Pow: return std::pow (ev (nd.a, V), ev (nd.b, V));
                case Lt: return ev (nd.a, V) < ev (nd.b, V) ? 1.0 : 0.0;
                case Gt: return ev (nd.a, V) > ev (nd.b, V) ? 1.0 : 0.0;
                case Le: return ev (nd.a, V) <= ev (nd.b, V) ? 1.0 : 0.0;
                case Ge: return ev (nd.a, V) >= ev (nd.b, V) ? 1.0 : 0.0;
                case Eq: return std::abs (ev (nd.a, V) - ev (nd.b, V)) < 1e-9 ? 1.0 : 0.0;
                case Ne: return std::abs (ev (nd.a, V) - ev (nd.b, V)) >= 1e-9 ? 1.0 : 0.0;
                case Fn: break;
            }
            if (nd.fn == F_IF) return ev (nd.a, V) != 0.0 ? ev (nd.b, V) : ev (nd.c, V);
            const double a = ev (nd.a, V);
            switch (nd.fn)
            {
                case F_SIN: return std::sin (a); case F_COS: return std::cos (a); case F_TAN: return std::tan (a);
                case F_ASIN: return std::asin (std::fmax (-1.0, std::fmin (1.0, a))); case F_ACOS: return std::acos (std::fmax (-1.0, std::fmin (1.0, a))); case F_ATAN: return std::atan (a);
                case F_SINH: return std::sinh (std::fmax (-30.0, std::fmin (30.0, a))); case F_COSH: return std::cosh (std::fmax (-30.0, std::fmin (30.0, a))); case F_TANH: return std::tanh (a);
                case F_EXP: return std::exp (std::fmin (a, 60.0)); case F_LN: return a > 0 ? std::log (a) : 0.0; case F_LOG: return a > 0 ? std::log10 (a) : 0.0; case F_LOG2: return a > 0 ? std::log2 (a) : 0.0;
                case F_SQRT: return a >= 0 ? std::sqrt (a) : 0.0; case F_CBRT: return std::cbrt (a); case F_ABS: return std::abs (a); case F_SIGN: return a > 0 ? 1.0 : (a < 0 ? -1.0 : 0.0);
                case F_FLOOR: return std::floor (a); case F_CEIL: return std::ceil (a); case F_ROUND: return std::floor (a + 0.5); case F_FRACT: return fractf (a);
                case F_SAW: return 2.0 * fractf (a) - 1.0;
                case F_TRI: { double f = fractf (a); return f < 0.5 ? 4.0 * f - 1.0 : 3.0 - 4.0 * f; }
                case F_SQR: return fractf (a) < 0.5 ? 1.0 : -1.0;
                case F_NOISE: return hashNoise (a);
            }
            const double b = ev (nd.b, V);
            switch (nd.fn)
            {
                case F_ATAN2: return std::atan2 (a, b); case F_MIN: return std::fmin (a, b); case F_MAX: return std::fmax (a, b); case F_POW: return std::pow (a, b);
                case F_MODF: return std::abs (b) < 1e-12 ? 0.0 : a - b * std::floor (a / b); case F_STEP: return b >= a ? 1.0 : 0.0; case F_HYPOT: return std::hypot (a, b);
            }
            const double c = ev (nd.c, V);
            switch (nd.fn)
            {
                case F_CLAMP: return std::fmin (std::fmax (a, std::fmin (b, c)), std::fmax (b, c));
                case F_MIX: return a + (b - a) * c;
                case F_SMOOTH: { double w = b - a; if (std::abs (w) < 1e-12) return c >= a ? 1.0 : 0.0; double t = std::fmax (0.0, std::fmin (1.0, (c - a) / w)); return t * t * (3.0 - 2.0 * t); }
            }
            return 0.0;
        }
    };

    Expr::Expr() : impl (new Impl) {}
    Expr::~Expr() = default;
    Expr::Expr (Expr&&) noexcept = default;
    Expr& Expr::operator= (Expr&&) noexcept = default;
    bool Expr::valid() const { return impl && impl->root >= 0; }

    bool Expr::compile (const std::string& text, std::string& error)
    {
        impl.reset (new Impl); auto& I = *impl; I.s = I.begin = text.c_str();
        I.skip();
        if (*I.s == 0) { error = "empty formula"; return false; }
        int r = I.parseCmp();
        if (r >= 0) { I.skip(); if (*I.s != 0) { I.fail (std::string ("unexpected '") + *I.s + "'"); r = -1; } }
        if (r < 0) { error = I.err.empty() ? "error" : I.err; I.n.clear(); I.root = -1; return false; }
        I.root = r; error.clear(); I.s = I.begin = nullptr; return true;
    }

    double Expr::eval (double x, double m, double a, double b, double c, double d) const
    {
        if (! valid()) return 0.0;
        const double V[7] = { x, 2.0 * kPi * x, m, a, b, c, d };
        double v = impl->ev (impl->root, V);
        return std::isfinite (v) ? v : 0.0;
    }
}
