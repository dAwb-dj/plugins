// Essais de l'arpégiateur, des clips et de l'horloge. Inclus par EngineTests.cpp.
#pragma once

struct Event { long at; bool on; int note; float velocity; };
/** Un hôte en miniature : blocs, tempo, lecture, sauts de position. */
struct Stage
{
    Player p; std::unique_ptr<Score> bank = std::make_unique<Score>(); Score& s() { return *bank; } Player::Setup set; std::vector<Event> heard; double bpm = 120, ppq = 0; bool plays = false; long now = 0; int block = 256; int down[128] {}; bool wild = false; std::vector<float> lane;
    Stage() { for (auto& a : s().arps) a = std::make_shared<Arp>(); p.prepare (sr); }
    void arp (const Arp& a, int slot = 0) { set.mode = PlayMode::arp; s().arps[(size_t) slot] = std::make_shared<Arp> (a); }
    void clip (Phrase c, int slot = 0) { c.tidy(); set.mode = PlayMode::clip; s().clips[(size_t) slot] = std::make_shared<Phrase> (c); }
    auto out() { return [this] (bool on, int n, float v) { heard.push_back ({ now, on, n, v }); if (n < 0 || n > 127) { wild = true; return; } if (on) ++down[n]; else { if (down[n] == 0) wild = true; down[n] = 0; } }; }
    void run (double beats, std::vector<std::pair<int, float>> keys = {}) // vélocité 0 : touche lâchée ; toutes au début
    {
        for (long left = std::lround (beats * 60 / bpm * sr); left > 0;)
        {
            const auto n = (int) std::min<long> (left, block); p.follow (set, bank.get(), bpm, ppq, plays, out());
            for (const auto& [k, v] : keys) if (v > 0) p.keyDown (k, v, out()); else p.keyUp (k, out()); keys.clear();
            for (int at = 0; at < n;) { const auto step = p.until (n - at); if (step == 0) { p.fire (out()); continue; } p.advance (step); at += step; now += step; }
            p.show(); if (const auto m = p.macro (0); m >= 0) lane.push_back (m); if (plays) ppq += n * bpm / 60 / sr; left -= n;
        }
    }
    std::vector<int> notes() const { std::vector<int> v; for (const auto& e : heard) if (e.on) v.push_back (e.note); return v; }
    std::vector<long> onsets() const { std::vector<long> v; for (const auto& e : heard) if (e.on) v.push_back (e.at); return v; }
    int stuck() const { auto n = 0; for (const auto d : down) n += d; return n; }
};
static std::string list (const std::vector<int>& v) { std::string s; for (const auto x : v) s += std::to_string (x) + " "; return s; }

static void arpAndClips()
{
    const std::vector<std::pair<int, float>> chord { { 64, 0.8f }, { 60, 0.8f }, { 67, 0.8f } }, up { { 64, 0 }, { 60, 0 }, { 67, 0 } };
    const auto same = [] (const std::vector<int>& got, const std::vector<int>& want, const std::string& what) { check (got == want, what + (got == want ? "" : " : " + list (got) + "au lieu de " + list (want))); };
    {
        const std::pair<ArpShape, std::vector<int>> forms[] { { ArpShape::up, { 60, 64, 67, 60, 64, 67, 60, 64 } }, { ArpShape::down, { 67, 64, 60, 67, 64, 60, 67, 64 } }, { ArpShape::upDown, { 60, 64, 67, 64, 60, 64, 67, 64 } }, { ArpShape::downUp, { 67, 64, 60, 64, 67, 64, 60, 64 } },
                                                             { ArpShape::inward, { 60, 67, 64, 60, 67, 64, 60, 67 } }, { ArpShape::outward, { 64, 67, 60, 64, 67, 60, 64, 67 } }, { ArpShape::played, { 64, 60, 67, 64, 60, 67, 64, 60 } } };
        for (const auto& [shape, want] : forms) { Stage x; Arp a; a.shape = shape; x.arp (a); x.plays = true; x.run (2, chord); same (x.notes(), want, "Arpege " + arpShapeNames[(size_t) shape]); }
        Stage x; Arp a; a.octaves = 2; a.repeat = 2; x.arp (a); x.plays = true; x.run (2, { { 60, 1.0f }, { 64, 1.0f } }); same (x.notes(), { 60, 60, 64, 64, 72, 72, 76, 76 }, "Deux octaves, chaque note deux fois");
        Stage c; Arp d; d.shape = ArpShape::chord; d.rate = 6; c.arp (d); c.plays = true; c.run (2, chord); check (c.notes().size() == 6, "Arpege Chord : tout l'accord a chaque pas");
    }
    {   // Précision : doubles croches à 120, swing, répétitions d'un pas, blocs de toutes tailles.
        const auto times = [&] (int block, float swing) { Stage x; x.block = block; Arp a; a.swing = swing; a.steps[2].ratchet = 3; a.steps[5].on = false; x.arp (a); x.plays = true; x.run (4, chord); return x.onsets(); };
        const auto even = times (256, 0), odd = times (37, 0), swung = times (512, 0.5f); std::vector<long> want; for (int i = 0; i < 16; ++i) if (i != 5) for (int r = 0; r < (i == 2 ? 3 : 1); ++r) want.push_back (i * 6000 + r * 2000);
        auto off = 0L; if (even.size() == want.size()) for (size_t i = 0; i < want.size(); ++i) off = std::max (off, std::abs (even[i] - want[i])); else off = 99999; check (off <= 1, "Double croche a 120, repetition triple et pas muet : a " + std::to_string (off) + " echantillon pres");
        check (even == odd, "Memes dates par blocs de 256 ou de 37"); check (swung.size() == want.size() && std::abs (swung[1] - 7500) <= 1, "Swing 50 % : le deuxieme pas tombe a 7500 echantillons");
    }
    {   // Chance, vélocité, décalage, touche fixe et transposition d'un pas
        const auto count = [&] (float chance) { Stage x; Arp a; a.chance = chance; x.arp (a); x.plays = true; x.run (64, chord); return x.notes().size(); }; const auto half = count (0.5f); check (count (1) == 256 && count (0) == 0 && half > 100 && half < 156, "Probabilite 50 % : " + std::to_string (half) + " pas sur 256");
        const auto again = [&] (double from) { Stage x; Arp a; a.chance = 0.5f; a.shape = ArpShape::random; x.arp (a); x.plays = true; x.ppq = from; x.run (8, chord); return x.notes(); }; check (again (16) == again (16), "Meme passage du morceau, memes tirages");
        Stage x; Arp a; a.length = 4; a.offset = 1; a.steps[1] = { true, 1, 12, 0.5f, 1, 1, 1 }; a.steps[2] = { true, 3, 0, 1, 1, 1, 1 }; x.arp (a); x.plays = true; x.run (0.45, chord); same (x.notes(), { 72, 67 }, "Decalage du motif, touche fixe, transposition d'un pas"); check (std::abs (x.heard[0].velocity - 0.4f) < 0.01f, "Velocite du pas fois celle de la touche");
    }
    {   // Aucune note bloquée, quoi qu'il arrive
        const auto clean = [&] (const Stage& x, const std::string& what) { check (x.stuck() == 0 && ! x.wild && ! x.heard.empty(), what + " : " + std::to_string (x.stuck()) + " note bloquee"); };
        Arp longer; longer.gate = 1.9f; Phrase c; c.length = 4; c.notes = { { 0, 3.9f, 60, 0.8f }, { 1, 2, 64, 0.8f }, { 3.5f, 2, 67, 0.8f } }; auto s = c; s.song = true;
        for (int kind = 0; kind < 3; ++kind)
        {
            const auto name = std::string (kind == 0 ? "Arpege" : kind == 1 ? "Clip lance par une touche" : "Clip cale sur le morceau"); const auto make = [&] { auto x = std::make_unique<Stage>(); if (kind == 0) x->arp (longer); else x->clip (kind == 1 ? c : s); x->plays = true; x->run (2.3, kind == 2 ? std::vector<std::pair<int, float>>() : chord); return x; };
            { auto x = make(); const auto going = x->stuck(); x->plays = false; x->run (0.01); check (going > 0, name + " : des notes sonnent avant l'arret"); clean (*x, name + ", arret"); const auto n = x->heard.size(); x->run (4); check (x->heard.size() == n, name + ", arret : plus rien ne part"); }
            { auto x = make(); for (int i = 0; i < 5; ++i) { x->ppq = 0.77; x->run (1.13); } x->plays = false; x->run (0.01); clean (*x, name + ", bouclage de l'hote"); }
            { auto x = make(); for (const auto t : { 60.0, 240.0, 33.0, 180.0, 999.0 }) { x->bpm = t; x->run (1.3); } x->plays = false; x->run (0.01); clean (*x, name + ", changements de tempo"); }
            { auto x = make(); x->set.mode = PlayMode::keys; x->run (0.01); clean (*x, name + ", passage au jeu direct"); }
            { auto x = make(); x->set.arp = x->set.clip = 5; x->run (0.01); x->plays = false; x->run (0.01); clean (*x, name + ", changement d'emplacement"); }
            { auto x = make(); auto next = std::make_unique<Score> (x->s()); next->arps[0] = std::make_shared<Arp>(); auto e = c; e.notes.clear(); e.song = kind == 2; next->clips[0] = std::make_shared<Phrase> (e); x->bank = std::move (next); x->run (0.5); x->plays = false; x->run (0.01); clean (*x, name + ", modifie pendant la lecture"); }
            { auto x = make(); x->p.releaseAll (x->out()); clean (*x, name + ", toutes notes coupees"); }
            { auto x = make(); x->set.transpose = 5; x->set.scale = 3; x->run (1.1); x->set.transpose = -7; x->run (0.6); x->plays = false; x->run (0.01); clean (*x, name + ", transposition en route"); }
            if (kind != 2) { auto x = make(); x->run (0.01, up); clean (*x, name + ", touches lachees"); }
        }
        { Stage x; x.arp (longer); x.run (1.1, chord); x.p.setPedal (true, x.out()); x.run (1, up); const auto on = x.stuck(); x.p.setPedal (false, x.out()); check (on > 0 && x.stuck() == 0, "Pedale : l'arpege continue, puis s'arrete avec elle"); }
        { Stage x; Arp a; a.latch = true; x.arp (a); x.plays = true; x.run (1, chord); x.run (1, up); const auto n = x.notes().size(); x.run (1); check (x.notes().size() > n, "Hold : l'arpege continue sans les touches"); x.set.mode = PlayMode::keys; x.run (0.1); clean (x, "Hold, passage au jeu direct"); x.set.mode = PlayMode::arp; const auto m = x.notes().size(); x.run (1); check (x.notes().size() == m, "Hold : l'accord oublie ne revient pas"); x.run (0.5, chord); x.run (0.5, up); x.plays = false; x.run (1); clean (x, "Hold, arret du morceau"); }
        { Stage x; x.run (0.1, { { 60, 1.0f } }); x.set.transpose = 7; x.run (0.1); x.run (0.1, { { 60, 0.0f } }); clean (x, "Jeu direct transpose pendant la note"); }
        { Stage x; x.run (0.1, chord); x.set.mode = PlayMode::arp; x.run (1); x.run (0.1, up); clean (x, "Accord tenu pendant le passage a l'arpege"); check (x.notes().size() > 4, "L'accord tenu est repris par l'arpege"); }
        { // Hasard : cent mille gestes, aucune fuite
            Stage x; Random r; for (int i = 0; i < 3; ++i) { Arp a; a.shape = (ArpShape) (i * 3); a.latch = i == 2; a.rate = 9 + i; a.gate = 0.5f + 0.7f * (float) i; a.steps[1].ratchet = 4; x.s().arps[(size_t) i] = std::make_shared<Arp> (a); auto p = c; p.song = i == 1; p.loop = i != 2; p.latch = i == 2; p.launch = i; p.length = 1.5f + (float) i; p.tidy(); x.s().clips[(size_t) i] = std::make_shared<Phrase> (p); }
            for (int i = 0; i < 100000; ++i)
            {
                x.block = 1 + (int) (r.bits() % 700); const auto k = 40 + (int) (r.bits() % 40);
                switch (r.bits() % 12) { case 0: x.plays = ! x.plays; break; case 1: x.ppq = r.unit() * 64; break; case 2: x.bpm = 20 + 400 * r.unit(); break; case 3: x.set.mode = (PlayMode) (r.bits() % 3); break; case 4: x.set.arp = (int) (r.bits() % 4); x.set.clip = (int) (r.bits() % 4); break; case 5: x.p.setPedal (r.bits() & 1, x.out()); break; case 6: x.set.transpose = (int) (r.bits() % 48) - 24; x.set.scale = (int) (r.bits() % 16); break; case 7: x.p.recording = (r.bits() & 3) == 0; break; default: break; }
                x.run (0.02, { { k, r.bits() & 1 ? 0.7f : 0.0f } });
            }
            x.p.recording = false; x.p.setPedal (false, x.out()); x.plays = false; x.set.mode = PlayMode::keys; std::vector<std::pair<int, float>> all; for (int k = 0; k < 128; ++k) all.push_back ({ k, 0 }); x.run (0.5, all); check (x.stuck() == 0 && ! x.wild, "Cent mille gestes au hasard : " + std::to_string (x.stuck()) + " note bloquee sur " + std::to_string (x.notes().size()));
        }
    }
    {   // Clips
        Phrase c; c.length = 2; c.notes = { { 0, 0.5f, 60, 0.8f }, { 0.5f, 0.5f, 64, 0.8f }, { 1.5f, 1, 67, 0.8f } }; c.lanes[0] = { { 0, 0 }, { 2, 1 } };
        Stage x; x.clip (c); x.plays = true; x.ppq = 7.3; x.run (4, { { 62, 1.0f } }); same (x.notes(), { 62, 66, 69, 62, 66, 69 }, "Clip lance par un re : transpose de deux demi-tons, en boucle"); check (x.lane.size() > 10 && x.lane.front() < 0.05f && *std::max_element (x.lane.begin(), x.lane.end()) > 0.97f, "Automation de macro du clip : de 0 a 1");
        auto one = c; one.loop = false; Stage o; o.clip (one); o.run (6, { { 60, 1.0f } }); same (o.notes(), { 60, 64, 67 }, "Clip sans boucle : joue une fois, transport arrete");
        auto song = c; song.song = true; Stage s; s.clip (song); s.plays = true; s.ppq = 2.4; s.run (3.6); same (s.notes(), { 64, 67, 60, 64, 67 }, "Clip cale sur le morceau, pris en route"); check (std::abs (s.onsets()[0] - 2400) <= 1, "La note suivante tombe a sa place");
        auto bar = c; bar.launch = 2; Stage b; b.clip (bar); b.plays = true; b.ppq = 1; b.run (3.2, { { 60, 1.0f } }); check (b.notes().size() == 1 && std::abs (b.onsets()[0] - 72000) <= 1, "Lancement a la mesure suivante");
        Stage r; Phrase blank; r.clip (blank); r.p.recording = true; r.run (0.5); r.run (1, { { 50, 0.5f } }); r.run (0.5, { { 50, 0.0f } }); Player::Take t[2] {}; const auto two = r.p.pull (t[0]) && r.p.pull (t[1]); check (two && t[0].on && t[0].at < 0.001f && ! t[1].on && std::abs (t[1].at - 1) < 0.002f, "Enregistrement : commence a la premiere note, duree juste"); check (r.notes().size() == 1, "On s'entend en enregistrant");
    }
    {   // Texte, gammes
        Arp a; a.shape = ArpShape::inward; a.length = 7; a.swing = 0.3f; a.steps[3] = { false, 2, -5, 0.4f, 1.5f, 0.6f, 4 }; a.steps[4].on = false; const auto b = Arp::parse (a.text()); check (b.text() == a.text() && b.steps[3] == a.steps[3] && ! b.steps[4].on && b.length == 7, "Motif ecrit puis relu");
        Phrase c; c.length = 8; c.notes = { { 1.0f / 3, 0.25f, 61, 0.5f } }; c.lanes[7] = { { 0, 0.5f }, { 4, 1 } }; const auto d = Phrase::parse (c.text()); check (d.text() == c.text() && d.notes.size() == 1 && d.lanes[7].size() == 2, "Clip ecrit puis relu");
        for (const auto* bad : { "", "shape=99;steps=;rate=-4", "steps=1,2,3,4,5,6,7,8|||||;len=nan", "notes=1,2|a,b,c|1e30,1e30,999,7;len=1e30;m9=1,1;m1=3" }) { const auto p = Arp::parse (bad); const auto q = Phrase::parse (bad); check (p.length >= 1 && p.length <= stepCount && (int) p.shape < (int) ArpShape::count && q.length <= 256 && std::all_of (q.notes.begin(), q.notes.end(), [] (const ClipNote& n) { return n.note >= 0 && n.note < 128 && std::isfinite (n.start); }), "Texte abime sans danger"); }
        check (inScale (61, 0, 1) == 60 && inScale (63, 0, 1) == 62 && inScale (61, 2, 1) == 61 && inScale (66, 9, 11) == 67, "Gammes : la note la plus proche");
    }
    {   // Zones d'un oscillateur
        const auto level = [] (int key, float velocity) { Rig x; x.set ("a_key_low", 48); x.set ("a_key_high", 60); x.set ("a_vel_low", 64); x.push(); x.e->noteOn (key, velocity); x.play (0.2); return rms (x.l, 0.05, 0.2); };
        check (level (48, 1) > -30 && level (60, 0.6f) > -30 && level (61, 1) < -150 && level (47, 1) < -150 && level (55, 0.4f) < -150, "Zones de touches et de velocite d'un oscillateur");
    }
    { Stage x; Arp a; a.shape = ArpShape::random; x.arp (a); x.heard.reserve (100000); x.plays = true; x.run (1, chord); const auto before = allocations.load(); x.run (64); check (allocations.load() == before, "Arpege : aucune allocation"); }
}
