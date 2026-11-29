#!/usr/bin/env python3
"""Adds the Swarm source (Source type 14) to patch/Eisenpuls_Synth.cmajor.  Own design (no code or data of another product).
A swarm of up to 16 sine partials whose frequency ratios are small particles in a force field:
 - member 1 is the anchored fundamental (ratio 1, so the pitch always follows the keyboard); member k sits at ratio t_k + x_k, t_k = k ^ (1 + 0.2 * Stretch) is its place in the (stretched) harmonic series;
 - Order = spring towards the place (x -> 0), Repel = inverse-square push between neighbours, Wander = random kicks, Spread = how far a member may stray (and the scatter at note on),
   Speed = time scale of the movement (critically damped, so Order = 1 makes the partials glide into the harmonic series after the attack, Order = 0 leaves them free-floating);
 - amplitude k^-e (Tilt sets e), Shimmer lets a member get louder while it moves, Width spreads the members over a fixed stereo image.
Parameters: ids SW_BASE + 16 * slot + j (layout.py SW), no mod matrix destinations (1584.. belongs to Warp 3).  State per voice and slot: Voice.sws (slot * 128): x 0..15, v 16..31, phase 32..47, ratio 48..63,
gain L 64..79, gain R 80..95, control counter 96.  Run after build_bp.py.  Idempotent.  Usage: build_sw.py [patch.cmajor]"""
import os, sys
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import layout as L, srcgen
PATCH = sys.argv[1] if len(sys.argv) > 1 else os.path.join(HERE, "..", "..", "patch", "Eisenpuls_Synth.cmajor")
LO, HI = srcgen.table(L.SW, 0)
DSP = r'''    // ---------------- Swarm source (tools/osc/build_sw.py) ----------------
    float[96] swP;        // slot * 16 + parameter
    const float[16] swLo = (@LO@);
    const float[16] swHi = (@HI@);
    const float[16] swPan = (0.0f, 0.6f, -0.6f, 0.9f, -0.3f, 0.3f, -0.9f, 0.5f, -0.5f, 0.8f, -0.8f, 0.2f, -0.2f, 0.7f, -0.7f, 0.4f);

    void swSet (int o, int j, float v)
    {
        swP.at (o * 16 + j) = v;
    }

    float swq (int o, int j)
    {
        return swP.at (o * 16 + j);
    }

    float swGet (int vi, int i)
    {
        return voices.at (vi).sws.at (i);
    }

    void swPut (int vi, int i, float v)
    {
        voices.at (vi).sws.at (i) = v;
    }

    void swNoteOn (int vi, int o)
    {
        if (int (op.at (o * 64) + 0.5f) != 14)
            return;

        int   sb    = o * 128;
        float bound = 0.15f + 1.35f * swq (o, 5);

        for (int i = 0; i < 128; ++i)
            voices.at (vi).sws.at (sb + i) = 0.0f;

        // the members start scattered around their places (the fundamental stays), then the forces take over
        for (int k = 1; k < 16; ++k)
            voices.at (vi).sws.at (sb + k) = bound * 0.8f * nextNoise();
    }

    // one control step (every 16 samples): forces -> velocities -> positions, then ratios and gains
    void swControl (int vi, int o, int n)
    {
        int   sb    = o * 128;
        float sr    = float (processor.frequency);
        float ord   = swq (o, 1);
        float rep   = swq (o, 2);
        float wan   = swq (o, 3);
        float spd   = swq (o, 4);
        float spr   = swq (o, 5);
        float tilt  = swq (o, 6);
        float str   = swq (o, 7);
        float shim  = swq (o, 8);
        float wid   = swq (o, 9);
        float ts    = 1.0f + 24.0f * spd;
        float dtau  = 16.0f / sr * ts;
        float bound = 0.15f + 1.35f * spr;
        float damp  = max (0.0f, 1.0f - 4.0f * float (sqrt (max (ord, 0.05f))) * dtau);
        float expo  = 1.0f + 0.2f * str;
        float e     = 1.0f - 0.8f * tilt;
        float kick  = 1.2f * wan * float (sqrt (dtau));
        float K     = 4.0f * ord;
        float sumsq = 0.0f;
        float rPrev = 1.0f;

        for (int k = 0; k < n; ++k)
        {
            float tk = float (pow (float (k + 1), expo));
            float xk = swGet (vi, sb + k);
            float vk = swGet (vi, sb + 16 + k);

            if (k > 0)
            {
                float rk = tk + xk;
                float tn = k + 1 < n ? float (pow (float (k + 2), expo)) + swGet (vi, sb + k + 1) : rk + 3.0f;
                float gdn = max (rk - rPrev, 0.2f);
                float gup = max (tn - rk, 0.2f);
                float a   = -K * xk + rep * 3.0f * (1.0f / (gdn * gdn) - 1.0f / (gup * gup));
                vk += clamp (a, -30.0f, 30.0f) * dtau + kick * nextNoise();
                vk *= damp;
                xk += vk * dtau;

                if (xk > bound)               { xk = bound;  vk = 0.0f; }
                else if (xk < -bound)         { xk = -bound; vk = 0.0f; }

                if (tk + xk < 1.2f)           { xk = 1.2f - tk; vk = 0.0f; }
            }
            else
            {
                xk = 0.0f;
                vk = 0.0f;
            }

            swPut (vi, sb + k, xk);
            swPut (vi, sb + 16 + k, vk);
            swPut (vi, sb + 48 + k, tk + xk);
            rPrev = tk + xk;

            float amp = float (pow (float (k + 1), -e)) * (1.0f + shim * clamp (vk * 0.4f, -0.9f, 0.9f));
            swPut (vi, sb + 64 + k, amp);
            sumsq += amp * amp;
        }

        float g = 0.55f / float (sqrt (max (sumsq, 0.000001f)));

        for (int k = 0; k < n; ++k)
        {
            float amp = swGet (vi, sb + 64 + k) * g * 1.4142f;
            float th  = (swPan.at (k) * wid + 1.0f) * 0.7853982f;
            swPut (vi, sb + 64 + k, amp * float (cos (th)));
            swPut (vi, sb + 80 + k, amp * float (sin (th)));
        }
    }

    float<2> swStep (int vi, int o, float freq)
    {
        int   sb  = o * 128;
        int   n   = clamp (int (swq (o, 0) + 0.5f), 2, 16);
        int   cnt = int (swGet (vi, sb + 96));

        if (cnt <= 0)
        {
            swControl (vi, o, n);
            cnt = 16;
        }

        swPut (vi, sb + 96, float (cnt - 1));

        float fn = freq / float (processor.frequency);
        float yl = 0.0f;
        float yr = 0.0f;

        for (int k = 0; k < n; ++k)
        {
            float inc = fn * swGet (vi, sb + 48 + k);
            float ph  = swGet (vi, sb + 32 + k) + inc;
            ph -= floor (ph);
            swPut (vi, sb + 32 + k, ph);

            if (inc < 0.45f)
            {
                float s = float (sin (6.2831853f * ph));
                yl += s * swGet (vi, sb + 64 + k);
                yr += s * swGet (vi, sb + 80 + k);
            }
        }

        return float<2> (clamp (yl, -2.0f, 2.0f), clamp (yr, -2.0f, 2.0f));
    }

'''.replace("@LO@", LO).replace("@HI@", HI)
STEP = '''                    else if (ty == 14)
                    {
                        float<2> sw = swStep (i, o, freq);
                        sL = sw[0];
                        sR = sw[1];
                        stereo = true;
                    }
'''
srcgen.install(PATCH, "                bpNoteOn (v, o);\n", "SW", L.SW, L.sw_id, 0, DSP,
               "        float[1024]   sws;    // Swarm source: state, slot * 128\n",
               "                swNoteOn (v, o);\n", STEP, "swSet", "swP", "tools/osc/build_sw.py", "NjoSw.h", "sw", L.SW_BASE, L.SW_STRIDE, dmax=False)
print("ok")
