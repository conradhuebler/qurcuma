#!/usr/bin/env python3
"""Builds lessons/*.qlesson.json from curcuma's test_cases/reaction_md inputs.

Run from the repository root: python3 scripts/make_example_lessons.py
Fields with a SimulationConfig counterpart are mapped; every other simplemd key goes
to mdExtraParams. ammonia.qlesson.json is written by hand and not touched here.
"""
import json
C = "external/curcuma/test_cases/"
HANDLED = {"method", "charge", "spin", "time_step", "thermostat", "temperature", "coupling",
           "max_time", "wall_type", "wall_potential", "wall_radius", "wall_temp", "wall_beta",
           "dump_frequency", "print_frequency", "threads", "no_center"}

def entry(name, role, jsonname, text):
    d = json.load(open(C + "reaction_md/" + jsonname + ".json"))
    s = d["simplemd"]
    sim = {"mode": "md", "method": s["method"], "charge": s.get("charge", 0), "spin": s.get("spin", 0),
           "timestep": s["time_step"], "steps": int(s["max_time"] / s["time_step"]),
           "temperature": s["temperature"], "thermostat": s.get("thermostat", "csvr"),
           "thermostatCoupling": s.get("coupling", 10.0), "writeTrajectory": True}
    if "wall_type" in s:
        sim.update(wallEnabled=True, wallType=1, wallPotential=1 if s["wall_potential"] == "logfermi" else 0,
                   wallRadius=s["wall_radius"], wallTemp=s["wall_temp"])
        if "wall_beta" in s:
            sim["wallBeta"] = s["wall_beta"]
    sim["mdExtraParams"] = {k: v for k, v in s.items() if k not in HANDLED}
    xyz = open(C + d["_input"].replace("test_cases/", "")).read()
    return {"name": name, "role": role, "description": text + " Source: " + jsonname + ".json. " + (d.get("_comment") or ""),
            "xyz": xyz, "sim": sim}

def lesson(title, desc, kw, entries):
    return {"format": "qurcuma-lesson", "version": 1,
            "meta": {"title": title, "description": desc, "license": "CC-BY-4.0", "language": "en",
                     "created": "", "modified": "", "qurcumaVersion": "",
                     "authors": [{"name": "", "orcid": "", "institution": "", "email": ""}], "keywords": kw},
            "structures": [entry(*e) for e in entries],
            "layout": {"panels": ["ProjectDock", "SimulationDock", "OutputViewDock"]}}

RUN = " Runs of this size take minutes to hours: choose a computer under Compute on in the Simulation panel."
L = {
 "haber-bosch": lesson("Haber-Bosch: ammonia synthesis",
    "Ammonia synthesis from N2 and H2 as GFN2 molecular dynamics, with and without an iron cluster." + RUN,
    ["ammonia", "Haber-Bosch", "molecular dynamics", "GFN2"],
    [("N2 + 3 H2, free", "control", "reactions-haber-bosch-gas-control", "Free dynamics at 1000 K; the reference."),
     ("N2 + 3 H2, N-N pulled", "forced", "reactions-haber-bosch-gas", "The two N atoms are pulled apart by a harmonic distance potential."),
     ("Fe4 with N2 + 3 H2, forced", "forced", "reactions-haber-bosch-fe4", "Fe4 held by tethers, N2 pulled apart.")]),
 "doebereiner": lesson("Doebereiner: hydrogen and oxygen on platinum",
    "2 H2 + O2 with and without a platinum cluster, GFN2 at 2000 K in a shrinking wall (reactive molecular dynamics)." + RUN,
    ["Doebereiner", "platinum", "catalysis", "molecular dynamics", "GFN2"],
    [("Gas only, singlet", "control", "reactions-doebereiner-control", "Control without Pt, spin 0."),
     ("Gas only, triplet", "control", "reactions-doebereiner-control-triplet", "Control without Pt, spin 2 occupation."),
     ("Pt4", "reaction", "reactions-doebereiner-pt4", "2 H2 + O2 on Pt4."),
     ("Pt7 gas only", "control", "reactions-doebereiner-pt7-control", "The gas of the Pt7 run without Pt."),
     ("Pt7, cold metal", "reaction", "reactions-doebereiner-pt7", "Pt region at 500 K, gas region at 2000 K.")]),
 "h2-on-platinum": lesson("H2 on platinum",
    "A hydrogen molecule on a small platinum cluster at 300 K (GFN2, 1 ps).",
    ["hydrogen", "platinum", "molecular dynamics", "GFN2"],
    [("H2 on Pt4", "reaction", "reactions-h2-pt4", "H2 on Pt4."), ("H2 on Pt7", "reaction", "reactions-h2-pt7", "H2 on Pt7.")]),
 "hot-gas": lesson("Hot dense gas mixtures",
    "Unphysically hot and dense gas boxes that show bond breaking and forming (GFN2)." + RUN,
    ["reactive molecular dynamics", "water-gas shift", "GFN2"],
    [("Soup of 45 atoms", "reaction", "reactions-soup45", "4000 K, dense; CPU only."),
     ("CO + H2O, 4000 K", "reaction", "reactions-wgs-gas", "3 CO + 3 H2O in a wall of radius 3.5 A."),
     ("CO + H2O, compressing wall", "reaction", "reactions-wgs-gas-compress", "The wall shrinks from 6.0 to 3.5 A.")]),
}
for name, obj in L.items():
    json.dump(obj, open("lessons/" + name + ".qlesson.json", "w"), indent=2, ensure_ascii=False)
    print(name, len(obj["structures"]))
