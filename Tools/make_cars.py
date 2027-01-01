#!/usr/bin/env python3
"""Writes Content/Data/Cars/*.json. Every car and maker here is invented for this game.
Edit the JSON afterwards for tuning; re-run only to reset to these values."""
import json, pathlib
OUT = pathlib.Path(__file__).resolve().parent.parent / "Content/Data/Cars"

def tq(peak, shape, red):
    """Torque curve from a peak (Nm) and a named shape, as [rpm, Nm] pairs."""
    S = {
        "na":    [(0, .55), (.15, .68), (.35, .86), (.55, .97), (.68, 1), (.82, .95), (.94, .84), (1, .74)],
        "turbo": [(0, .40), (.18, .62), (.28, .94), (.38, 1), (.62, 1), (.78, .90), (.92, .74), (1, .62)],
        "v8":    [(0, .60), (.18, .80), (.35, .95), (.52, 1), (.70, .98), (.85, .88), (1, .74)],
        "ev":    [(0, 1), (.30, 1), (.40, .80), (.55, .58), (.75, .425), (1, .30)],
    }[shape]
    return [[round(f * red), round(peak * m, 1)] for f, m in S]

def car(id, maker, name, cls, price, blurb, drive, mass, dims, wheel, aero, eng, gears, final, chassis, target, **kw):
    red = eng["red"]
    d = dict(id=id, maker=maker, name=name, **{"class": cls}, price=price, blurb=blurb, drive=drive, mass=mass,
             length=dims[0], width=dims[1], height=dims[2], wheelbase=dims[3], track=dims[4], cgHeight=dims[5], frontWeight=dims[6],
             wheelRadius=wheel[0], wheelWidth=wheel[1], dragCd=aero[0], frontalArea=aero[1], downforceCl=aero[2],
             torque=tq(eng["nm"], eng["shape"], red), redlineRpm=red, idleRpm=eng.get("idle", 850), launchRpm=eng.get("launch", 3000),
             engineInertia=eng.get("inertia", .16), cylinders=eng.get("cyl", 4), electric=eng["shape"] == "ev",
             shiftUpRpm=round(red * .96), shiftDownRpm=round(red * .36), shiftTime=eng.get("shift", .18), driveEfficiency=eng.get("eff", .88),
             gears=gears, finalDrive=final, reverseRatio=gears[0] * .95,
             tyreMu=chassis["mu"], brakeTorque=chassis["brake"], brakeFrontBias=chassis.get("bias", .66), handbrakeTorque=chassis.get("hand", 3200),
             springRate=chassis["spring"], dampingRatio=chassis.get("damp", .5), antiRoll=chassis.get("arb", .3), suspensionTravel=chassis.get("travel", .1), maxSteerDeg=chassis.get("steer", 35),
             target=dict(zeroTo100=target[0], brake100=target[1], topSpeed=target[2], lateralG=target[3]))
    d.update(kw)
    OUT.mkdir(parents=True, exist_ok=True)
    (OUT / f"{id}.json").write_text(json.dumps(d, indent=1) + "\n")

car("kestane_vanta", "Kestane", "Vanta", "Sport", 0, "Front-engined coupe. Balanced, honest, quick everywhere.", "RWD", 1480, (4.46, 1.88, 1.32, 2.62, 1.60, .48, .51), (.345, .265), (.31, 2.12, .22),
    dict(nm=545, shape="turbo", red=7000, cyl=6, launch=2600), [3.60, 2.25, 1.62, 1.25, 1.00, .80], 3.30, dict(mu=1.16, brake=9800, spring=52000), (4.4, 34.5, 285, 1.05))
car("orlo_pip", "Orlo", "Pip", "City", 9000, "Small, light, cheerful. Learns the city before you do.", "FWD", 1050, (3.72, 1.68, 1.47, 2.40, 1.46, .53, .62), (.295, .185), (.33, 2.05, .02),
    dict(nm=130, shape="na", red=6400, cyl=3, launch=2600, inertia=.10), [3.70, 2.05, 1.39, 1.03, .82], 4.05, dict(mu=.97, brake=5200, spring=27000, steer=39), (11.0, 41, 182, .86))
car("orlo_skirr", "Orlo", "Skirr", "Hot Hatch", 26000, "A Pip that went to the gym. Tugs at the wheel and loves it.", "FWD", 1290, (4.08, 1.80, 1.43, 2.55, 1.55, .50, .61), (.325, .235), (.33, 2.15, .08),
    dict(nm=330, shape="turbo", red=6800, cyl=4, launch=2300), [3.40, 2.10, 1.50, 1.15, .92, .76], 3.75, dict(mu=1.10, brake=7600, spring=40000, steer=37), (6.3, 36.5, 245, .98))
car("morrow_eighty", "Morrow", "Eighty", "Classic", 14000, "Boxy saloon from another decade. Slides politely.", "RWD", 1360, (4.62, 1.72, 1.40, 2.66, 1.46, .55, .54), (.310, .205), (.42, 2.05, 0.0),
    dict(nm=205, shape="na", red=6200, cyl=4, launch=2600, shift=.32), [3.75, 2.18, 1.42, 1.00, .82], 3.90, dict(mu=.94, brake=6200, spring=30000, damp=.42, steer=38), (9.3, 42.5, 192, .84))
car("kestane_lido", "Kestane", "Lido", "Roadster", 31000, "Open top, short wheelbase, no excuses.", "RWD", 1120, (3.96, 1.74, 1.24, 2.33, 1.50, .45, .51), (.310, .215), (.36, 1.82, .05),
    dict(nm=225, shape="na", red=7600, cyl=4, launch=3400, inertia=.11), [3.60, 2.15, 1.55, 1.20, 1.00, .83], 3.75, dict(mu=1.06, brake=6400, spring=36000, steer=37), (6.7, 37.5, 225, .97))
car("brannock_tor", "Brannock", "Tor", "Truck", 38000, "Full-size pickup. Gravel is a road, hills are a suggestion.", "AWD", 2250, (5.55, 2.02, 1.88, 3.45, 1.70, .72, .57), (.405, .275), (.46, 3.45, 0.0),
    dict(nm=590, shape="v8", red=5800, cyl=8, launch=2000, inertia=.26, shift=.24), [4.20, 2.55, 1.75, 1.30, 1.00, .78], 3.25, dict(mu=.96, brake=12200, spring=68000, travel=.17, arb=.4, steer=36), (6.7, 43.0, 205, .80), rearSplit=.60)
car("brannock_fell", "Brannock", "Fell", "SUV", 45000, "Family wagon on stilts with a surprising turn of speed.", "AWD", 1950, (4.78, 1.94, 1.68, 2.86, 1.64, .64, .54), (.370, .255), (.34, 2.70, .04),
    dict(nm=480, shape="turbo", red=6400, cyl=6, launch=2000, inertia=.2), [4.00, 2.50, 1.70, 1.28, 1.00, .78], 3.35, dict(mu=1.02, brake=11200, spring=56000, travel=.14, arb=.4), (6.1, 39.5, 235, .87), rearSplit=.58)
car("tidal_ebb", "Tidal", "Ebb", "Electric", 62000, "Silent saloon. One gear, all the torque, all the time.", "AWD", 2050, (4.88, 1.92, 1.42, 2.95, 1.66, .46, .49), (.355, .255), (.23, 2.25, .06),
    dict(nm=660, shape="ev", red=16500, cyl=0, idle=0, launch=0, inertia=.05, eff=.94), [1.0], 9.2, dict(mu=1.10, brake=13000, spring=62000), (4.0, 36.5, 245, .97), rearSplit=.60)
car("kestane_aurel", "Kestane", "Aurel", "Grand Tourer", 96000, "Big V8, long bonnet, crosses the island before lunch.", "RWD", 1690, (4.72, 1.95, 1.31, 2.75, 1.65, .47, .49), (.355, .295), (.31, 2.22, .30),
    dict(nm=690, shape="v8", red=7200, cyl=8, launch=2200, inertia=.22, shift=.10), [3.15, 2.05, 1.52, 1.18, .96, .78, .64], 3.30, dict(mu=1.24, brake=12200, spring=62000), (3.9, 32.5, 315, 1.12))
car("solenne_strix", "Solenne", "Strix", "Hyper", 240000, "Mid-engined, all-wheel drive, slightly unreasonable.", "AWD", 1420, (4.58, 2.02, 1.15, 2.68, 1.70, .40, .43), (.350, .320), (.33, 1.95, .85),
    dict(nm=780, shape="v8", red=8600, cyl=10, launch=3200, inertia=.14, shift=.05, eff=.90), [3.00, 2.10, 1.60, 1.28, 1.05, .87, .72], 3.40, dict(mu=1.36, brake=12800, spring=82000, damp=.6), (2.7, 29.5, 345, 1.28), rearSplit=.68)
print("wrote", len(list(OUT.glob("*.json"))), "cars")
