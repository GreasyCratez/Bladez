"""Tone selectors and factory programs of GreasyCratez Bladez -> src/bz_bank.h.

    python tools/bank.py              writes the bank with the level trims of tools/bank_levels.json (if there is one)
    python tools/bank.py --no-level   writes it without trims (what tests/probe --level measures)

A tone is one layer's 26 controls (all but Feet). A program is tone I + tone II + changes. Every setting is our own, made by
ear and by measurement on this engine; no factory data of any instrument is used. Keys in a program: a_x = layer I,
b_x = layer II, ab_x = both, anything else = the shared controls.
"""
import json
import pathlib
import sys

HERE = pathlib.Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import panel  # noqa: E402

ID = panel.ID
P = {p[0]: p for p in panel.params}
KEYS = panel.LAYER_IDS

BASE = dict(pspd=0.7, pwm=0, pw=50, sq=0, saw=1, noise=0, hpf=8, resh=0, lpf=1400, resl=10, il=1.5, al=1, fa=60, fd=700,
            fr=400, vcf=90, sine=0, aa=20, ad=800, ar=350, lvl=80, ib=30, iv=40, ab=50, av=35)
BASE["as"] = 85


def tone(**k):
    s = k.pop("sus", None)
    t = dict(BASE)
    if s is not None:
        t["as"] = s
    bad = set(k) - set(t)
    assert not bad, bad
    t.update(k)
    return t


TONES = [{
    "Panel": tone(),
    "String 1": tone(sq=1, saw=0, pw=58, pwm=48, pspd=0.8, hpf=190, resh=6, lpf=3600, resl=4, il=0.8, al=0.2, fa=160, fd=900,
                     fr=700, aa=110, ad=1200, sus=92, ar=520, lvl=80, ib=14, iv=18, ab=26, av=52),
    "String 3": tone(sq=1, saw=1, pw=62, pwm=62, pspd=1.7, hpf=90, lpf=1900, resl=8, il=1.0, al=0.4, fa=320, fd=1400, fr=900,
                     aa=260, ad=1500, sus=95, ar=900, lvl=76, ib=12, iv=15, ab=34, av=46),
    "Brass 1": tone(hpf=22, lpf=640, resl=16, il=2.6, al=1.5, fa=85, fd=900, fr=260, aa=22, ad=1200, sus=92, ar=260, lvl=84,
                    ib=36, iv=34, ab=62, av=44),
    "Flute": tone(sq=0, saw=1, noise=9, hpf=40, lpf=520, resl=12, il=1.2, al=0.8, fa=45, fd=260, fr=160, vcf=34, sine=82, aa=48,
                  ad=500, sus=88, ar=160, lvl=84, ib=18, iv=30, ab=30, av=46),
    "E Piano": tone(sq=1, saw=0, pw=74, hpf=60, resh=8, lpf=950, resl=14, il=0, al=1.1, fa=2, fd=480, fr=300, vcf=60, sine=58,
                    aa=2, ad=2600, sus=0, ar=260, lvl=86, ib=46, iv=52, ab=20, av=20),
    "Clav 1": tone(sq=1, saw=0, pw=84, hpf=420, resh=26, lpf=2600, resl=18, il=0, al=1.0, fa=1, fd=240, fr=120, vcf=95, aa=1,
                   ad=900, sus=12, ar=90, lvl=84, ib=40, iv=48, ab=24, av=46),
    "Harpsi 1": tone(sq=1, saw=0, pw=88, hpf=900, resh=16, lpf=9000, resl=6, il=0, al=0.6, fa=1, fd=350, fr=200, vcf=100, aa=1,
                     ad=1700, sus=0, ar=180, lvl=88, ib=12, iv=18, ab=10, av=20),
    "Organ 1": tone(sq=1, saw=0, pw=50, hpf=30, lpf=1300, resl=4, il=0, al=0, fa=5, fd=100, fr=60, vcf=62, sine=64, aa=4,
                    ad=200, sus=100, ar=55, lvl=78, ib=8, iv=6, ab=34, av=30),
    "Guitar 1": tone(sq=1, saw=1, pw=78, hpf=150, resh=22, lpf=1700, resl=20, il=0, al=1.6, fa=2, fd=420, fr=300, vcf=92, aa=1,
                     ad=1900, sus=8, ar=300, lvl=82, ib=42, iv=46, ab=20, av=40),
    "Funky 1": tone(sq=1, saw=1, pw=70, hpf=70, resh=20, lpf=520, resl=58, il=0, al=3.0, fa=3, fd=260, fr=160, vcf=88, aa=1,
                    ad=900, sus=42, ar=130, lvl=80, ib=52, iv=44, ab=46, av=56),
    "Funky 3": tone(hpf=260, resh=48, lpf=900, resl=44, il=0.6, al=2.4, fa=38, fd=330, fr=200, vcf=90, aa=2, ad=1100, sus=48,
                    ar=150, lvl=82, ib=48, iv=40, ab=52, av=66),
}, {
    "Panel": tone(lpf=1100),
    "String 2": tone(hpf=240, resh=4, lpf=3000, resl=4, il=0.9, al=0.2, fa=200, fd=900, fr=700, aa=150, ad=1200, sus=92, ar=620,
                     lvl=78, ib=14, iv=18, ab=26, av=52),
    "String 4": tone(sq=1, saw=0, pw=66, pwm=54, pspd=1.15, hpf=420, resh=10, lpf=5200, resl=6, il=1.0, al=0.3, fa=260, fd=1200,
                     fr=900, aa=220, ad=1500, sus=95, ar=880, lvl=74, ib=12, iv=15, ab=30, av=54),
    "Brass 2": tone(hpf=26, lpf=560, resl=20, il=3.0, al=1.8, fa=130, fd=1300, fr=320, aa=30, ad=1200, sus=94, ar=300, lvl=84,
                    ib=34, iv=34, ab=62, av=48),
    "Brass 3": tone(sq=1, saw=1, pw=58, hpf=110, resh=18, lpf=880, resl=34, il=2.2, al=1.9, fa=48, fd=420, fr=200, aa=10,
                    ad=900, sus=86, ar=190, lvl=76, ib=44, iv=38, ab=58, av=70),
    "Bass": tone(sq=1, saw=1, pw=56, hpf=8, lpf=300, resl=30, il=0, al=2.4, fa=3, fd=340, fr=150, vcf=92, sine=30, aa=1, ad=1700,
                 sus=62, ar=120, lvl=84, ib=42, iv=30, ab=44, av=20),
    "Clav 2": tone(sq=1, saw=0, pw=90, hpf=760, resh=34, lpf=3600, resl=12, il=0, al=0.8, fa=1, fd=200, fr=120, vcf=95, aa=1,
                   ad=760, sus=8, ar=90, lvl=84, ib=36, iv=48, ab=24, av=46),
    "Harpsi 2": tone(sq=1, saw=0, pw=82, hpf=1500, resh=12, lpf=12000, resl=4, il=0, al=0.4, fa=1, fd=300, fr=200, vcf=100, aa=1,
                     ad=1300, sus=0, ar=180, lvl=88, ib=10, iv=18, ab=10, av=16),
    "Organ 2": tone(sq=1, saw=0, pw=66, hpf=60, lpf=2400, resl=6, il=0, al=0.8, fa=1, fd=70, fr=60, vcf=46, sine=78, aa=3, ad=200,
                    sus=100, ar=55, lvl=74, ib=8, iv=6, ab=30, av=30),
    "Guitar 2": tone(sq=1, saw=0, pw=86, hpf=320, resh=30, lpf=2400, resl=24, il=0, al=1.3, fa=2, fd=300, fr=260, vcf=95, aa=1,
                     ad=1300, sus=4, ar=260, lvl=82, ib=40, iv=46, ab=20, av=36),
    "Funky 2": tone(sq=1, saw=0, pw=78, hpf=180, resh=40, lpf=700, resl=62, il=0, al=2.7, fa=2, fd=200, fr=140, vcf=90, aa=1,
                    ad=700, sus=30, ar=110, lvl=80, ib=54, iv=46, ab=48, av=60),
    "Funky 4": tone(noise=6, hpf=130, resh=30, lpf=620, resl=66, il=1.0, al=3.0, fa=95, fd=520, fr=240, vcf=86, aa=4, ad=1300,
                    sus=52, ar=170, lvl=80, ib=44, iv=38, ab=54, av=72),
}]
assert list(TONES[0]) == panel.TONES_I and list(TONES[1]) == panel.TONES_II

F16, F8, F5, F4, F2X, F2 = range(6)
OFF, CHO, TRE = range(3)
PROGRAMS = [
    # --- brass ---------------------------------------------------------------------------------------------------------
    ("Neon Skyline", "Brass 1", "Brass 2", dict(detune=9, a_lpf=560, b_lpf=480, ab_il=3.2, a_al=1.7, b_al=2.0, a_fa=240, b_fa=360,
        a_fd=2600, b_fd=3200, ab_fr=900, a_aa=40, b_aa=70, ab_ar=1300, ab_ab=72, ab_av=46, tvco=24, cdep=34, hmix=58, htime=7.5,
        htone=46, hpre=45, spread=45, lpan=30, drift=48)),
    ("Golden Poly Brass", "Brass 1", "Brass 2", dict(detune=7, hmix=26, htime=2.6, cdep=36)),
    ("Rain Over Sector 9", "Brass 2", "Brass 2", dict(detune=-11, a_feet=F16, ab_lpf=430, ab_il=3.8, a_al=1.9, b_al=2.3, a_fa=420,
        b_fa=650, ab_fd=4200, ab_fr=1600, ab_aa=120, ab_ar=2200, ab_ab=78, ab_av=50, hmix=70, htime=10.5, htone=40, hpre=60, emix=12,
        etime=5, efb=34, cdep=30, drift=60, tvco=26, spread=55)),
    ("Stadium Fanfare", "Brass 1", "Brass 3", dict(detune=10, a_lpf=900, b_lpf=1150, ab_fa=42, ab_fd=620, ab_aa=8, ab_ar=200,
        ab_ib=48, drive=42, hmix=34, htime=2.2, spread=55, cdep=26)),
    ("Soft Horn Section", "Brass 2", "Flute", dict(a_lpf=420, a_al=1.1, a_fa=130, a_fd=1500, a_resl=8, b_lvl=62, detune=5, mix=42,
        hmix=36, htime=3.4, tvco=16)),
    ("Fifth Avenue Brass", "Brass 1", "Brass 2", dict(b_feet=F5, b_lvl=62, detune=4, a_fa=60, b_fa=90, hmix=30, htime=2.8, cdep=40)),
    ("Tyrant Swell", "Brass 1", "Brass 3", dict(a_feet=F16, detune=14, ab_aa=420, ab_fa=1300, ab_il=4.0, ab_al=2.4, ab_fd=5200,
        ab_ar=1800, b_resl=46, ab_av=54, hmix=54, htime=8.0, drive=44, drift=60, spread=60)),
    ("Solo Expression", "Brass 1", "Brass 3", dict(voices=4, gtime=1.1, detune=6, a_lpf=780, b_lpf=820, ab_ab=80, ab_av=54, tvco=42,
        tspd=14, sspd=5.6, emix=22, etime=4, efb=36, hmix=34, htime=3.6, cdep=20)),
    # --- strings and pads -----------------------------------------------------------------------------------------------
    ("Celluloid Strings", "String 1", "String 2", dict(detune=8, cdep=58, cspd=12, hmix=36, htime=3.6, spread=55, lpan=45)),
    ("Tears Of Glass", "String 3", "String 4", dict(b_feet=F4, b_lvl=48, detune=6, ab_aa=620, ab_ar=2600, ab_fa=1500, hmix=66,
        htime=12, htone=60, hpre=50, cdep=46, cspd=8, emix=14, etime=5, efb=46, spread=70, lpan=60, drift=50)),
    ("Memory Pad", "String 3", "Brass 2", dict(b_lpf=620, b_fa=900, b_fd=4000, ab_aa=480, ab_ar=2400, b_al=1.0, detune=-7, hmix=56,
        htime=8.5, cdep=42, spread=60, lpan=40)),
    ("Night Flight Pad", "String 3", "Flute", dict(a_lpf=1200, ab_aa=700, ab_ar=3000, a_fa=2200, a_al=1.2, b_feet=F4, b_lvl=50, hmix=60,
        htime=9.0, htone=44, svcf=10, sspd=0.24, cdep=50, cspd=6, spread=66)),
    ("Origami Choir", "String 1", "Flute", dict(a_pwm=70, a_pspd=4.6, a_hpf=420, a_resh=44, a_lpf=1500, a_resl=44, b_sine=70, b_noise=14,
        ab_aa=340, ab_ar=1500, hmix=54, htime=6.5, detune=5, cdep=54, spread=50)),
    ("Slow Dawn", "String 3", "String 2", dict(b_feet=F16, ab_aa=1500, ab_fa=3600, ab_il=2.8, ab_al=1.6, ab_fd=9000, ab_ar=4200, a_lpf=900,
        b_lpf=1000, b_hpf=40, hmix=60, htime=10, cdep=40, spread=70, detune=9, drift=55)),
    ("Velvet Orchestra", "String 1", "String 2", dict(b_feet=F16, b_hpf=60, a_lpf=2600, b_lpf=1500, ab_aa=190, ab_ar=1100, detune=10,
        hmix=44, htime=4.6, cdep=52, spread=60, lpan=30, kbh=-14)),
    ("Polar Sheen", "String 4", "String 4", dict(a_feet=F4, b_feet=F8, a_hpf=1400, a_resh=30, a_lvl=54, ab_aa=900, ab_ar=3600,
        hmix=68, htime=13, htone=72, cdep=60, cspd=10, spread=75, lpan=70, detune=7)),
    # --- keys ------------------------------------------------------------------------------------------------------------
    ("Midnight E Piano", "E Piano", "E Piano", dict(b_pw=62, b_sine=70, b_vcf=40, detune=5, cmode=TRE, cspd=6, cdep=34, hmix=22,
        htime=2.2, spread=20)),
    ("Hotel Tines", "E Piano", "Harpsi 2", dict(b_lvl=26, b_ad=420, b_lpf=6000, a_sine=74, a_vcf=50, cmode=TRE, cspd=4, cdep=52,
        hmix=18, htime=1.8)),
    ("City Clav", "Clav 1", "Clav 2", dict(detune=4, cdep=22, hmix=10, htime=1.2, drive=40)),
    ("Baroque Machine", "Harpsi 1", "Harpsi 2", dict(b_feet=F4, b_lvl=62, detune=5, cdep=28, hmix=30, htime=2.8, spread=45)),
    ("Funk Regulator", "Funky 1", "Clav 2", dict(b_lvl=50, tvcf=10, cdep=20, hmix=10, htime=1.0, drive=48)),
    ("Reel Guitar", "Guitar 1", "Guitar 2", dict(detune=6, emix=24, etime=3, efb=38, hmix=20, htime=2.0, spread=45)),
    ("Cathedral Organ", "Organ 1", "Organ 2", dict(b_feet=F4, a_sine=80, ab_ar=140, detune=3, hmix=56, htime=6.5, cdep=36, cspd=30)),
    ("Combo Organ", "Organ 1", "Organ 2", dict(b_feet=F2X, b_lvl=46, detune=2, cmode=TRE, cspd=20, cdep=36, hmix=16, htime=1.6, svco=14,
        sspd=6.2, drive=40)),
    # --- plucks and bells --------------------------------------------------------------------------------------------------
    ("Circuit Harp", "Guitar 1", "Harpsi 1", dict(b_feet=F4, b_lvl=48, b_hpf=700, emix=34, etime=3, efb=52, hmix=46, htime=5.5, spread=70)),
    ("Chrome Marimba", "E Piano", "Organ 2", dict(b_feet=F2, b_sus=0, b_ad=130, b_lvl=44, a_ad=620, a_sine=88, a_vcf=26, hmix=34, htime=2.6,
        emix=16, etime=2, efb=30, spread=55)),
    ("Ring Bells", "E Piano", "Harpsi 2", dict(a_sine=90, a_vcf=20, a_ad=5200, ab_ar=3200, b_feet=F4, b_lvl=34, b_ad=2600, rmod=62, rspd=620,
        rdep=0, hmix=52, htime=7.0, spread=60, tvco=0)),
    ("Lacquer Pluck", "Funky 1", "Guitar 2", dict(a_resl=40, a_sus=0, a_ad=520, a_fd=180, b_sus=0, b_ad=460, emix=30, etime=1, efb=44, hmix=28,
        htime=3.0, spread=60)),
    ("Raindrop Arpeggio", "Harpsi 1", "E Piano", dict(a_lpf=3600, a_ad=420, b_ad=700, b_feet=F4, b_lvl=58, emix=40, etime=3, efb=60, etone=60,
        hmix=50, htime=6.0, spread=80)),
    ("Lantern Mallets", "Flute", "E Piano", dict(a_aa=2, a_sus=0, a_ad=900, a_noise=0, b_feet=F4, b_ad=1500, hmix=44, htime=4.5, cdep=30,
        spread=50)),
    ("Zither Drift", "Guitar 2", "Harpsi 2", dict(ab_ad=2600, b_feet=F8, detune=16, drift=80, hmix=42, htime=5.0, emix=14, etime=5,
        spread=70, tbend=12)),
    ("Bent Strings Pluck", "Guitar 1", "Funky 2", dict(tbend=34, b_resl=40, b_lvl=54, hmix=30, htime=3.0, emix=18, etime=4, efb=34)),
    # --- bass ----------------------------------------------------------------------------------------------------------------
    ("Undercity Bass", "Funky 1", "Bass", dict(a_feet=F16, b_feet=F16, a_resl=30, a_lpf=260, a_al=2.6, voices=3, detune=5, cdep=14, hmix=6,
        htime=1.2, drive=46, spread=0, lpan=10, tvco=6)),
    ("Round Sine Bass", "Flute", "Bass", dict(a_feet=F16, b_feet=F16, a_aa=2, a_noise=0, a_sine=95, a_vcf=20, b_lvl=54, b_al=1.6, voices=4,
        gtime=0.35, cdep=8, hmix=4, htime=1.0, spread=0, lpan=0, drive=34, tvco=6)),
    ("Growl Pedal", "Brass 1", "Bass", dict(ab_feet=F16, a_lpf=360, a_fa=30, a_al=2.4, b_resl=44, voices=3, detune=12, drive=64, hmix=12,
        htime=1.8, cdep=20, lpan=25, spread=10)),
    ("Rubber Wah Bass", "Funky 3", "Bass", dict(ab_feet=F16, a_hpf=30, a_resh=8, a_resl=62, a_fa=70, b_lvl=70, voices=4, gtime=0.25, cdep=12,
        hmix=6, htime=1.2, drive=40, spread=0, lpan=10)),
    ("Sequencer Bass", "Funky 1", "Bass", dict(a_feet=F16, b_feet=F8, a_lpf=330, a_resl=46, a_fd=150, b_fd=190, ab_sus=0, a_ad=300, b_ad=360,
        ab_ar=70, voices=3, emix=18, etime=2, efb=34, hmix=8, htime=1.4, cdep=14, spread=0, lpan=20)),
    ("Unison Tectonic", "Brass 3", "Brass 2", dict(ab_feet=F16, voices=2, uni=46, a_lpf=420, b_lpf=380, detune=9, drive=58, hmix=22, htime=3.0,
        spread=70, cdep=22)),
    # --- leads ----------------------------------------------------------------------------------------------------------------
    ("Vapor Lead", "Brass 3", "Brass 1", dict(voices=4, gtime=0.7, detune=8, a_lpf=1300, b_lpf=1000, ab_ab=70, tvco=44, sspd=5.5, emix=28,
        etime=5, efb=42, hmix=40, htime=5.0, cdep=24)),
    ("Whistle Lead", "Flute", "Organ 2", dict(voices=4, gtime=0.6, a_sine=100, a_vcf=12, a_noise=5, b_feet=F4, b_lvl=22,
        b_vcf=0, ab_aa=30, ab_ar=300, tvco=52, sspd=5.8, emix=26, etime=5, efb=40, hmix=44, htime=5.2, cdep=16)),
    ("Resonant Solo", "Funky 3", "Brass 3", dict(voices=3, gtime=0.5, a_resl=66, a_fa=60, a_fd=900, b_lvl=62, tvco=40, emix=24, etime=4, efb=38,
        hmix=26, htime=3.0, drive=52)),
    ("Fifths Lead", "Brass 3", "Brass 3", dict(b_feet=F5, b_lvl=66, voices=4, gtime=0.4, a_lpf=1200, emix=20, etime=3, hmix=30, htime=3.4,
        tvco=36, drive=48)),
    ("Theremin Ghost", "Flute", "String 4", dict(voices=4, gtime=3.2, a_sine=100, a_vcf=10, b_lvl=20, b_hpf=700, ab_aa=160, ab_ar=700, svco=26,
        sspd=5.9, tvco=40, hmix=58, htime=7.0, emix=12, etime=5)),
    ("Four Stack Lead", "Brass 1", "Brass 3", dict(voices=2, uni=38, a_lpf=1100, b_lpf=1300, detune=6, tvco=30, emix=22, etime=3, efb=36, hmix=28,
        htime=3.0, spread=80, drive=40)),
    # --- touch: pressure does the work -------------------------------------------------------------------------------------------
    ("Press To Bloom", "Brass 2", "String 4", dict(a_lpf=300, a_al=0.6, a_ib=16, a_ab=95, a_av=56, b_lvl=36, b_lpf=1400, b_ab=70, b_av=90, ab_aa=90,
        ab_ar=1600, tvco=28, hmix=50, htime=6.5, spread=55, cdep=36)),
    ("Second Synth Rises", "Flute", "Brass 1", dict(b_lvl=22, b_lpf=520, b_al=0.4, b_ab=90, b_av=100, a_av=10, ab_ar=900, hmix=44, htime=5.0,
        tvco=26, emix=12, etime=5)),
    ("Rotor Under Thumb", "Organ 1", "Organ 2", dict(b_feet=F4, svco=9, svca=22, sspd=1.1, tspd=88, tvco=10, hmix=30, htime=3.0, cdep=44, cspd=26,
        drive=44)),
    ("Finger Vibrato Cello", "String 2", "String 3", dict(a_saw=1, a_sq=0, a_feet=F16, b_feet=F16, a_lpf=1300, a_hpf=70, b_hpf=50,
        b_lpf=900, b_lvl=62, ab_aa=130, ab_ar=600, ab_ab=54, ab_av=62, tvco=56, sspd=5.4, voices=1, hmix=36, htime=3.6)),
    ("Aftertouch Growler", "Funky 4", "Brass 3", dict(a_feet=F16, ab_lpf=420, a_resl=54, tvcf=66, sspd=24, tvco=10, ab_ab=60, drive=60,
        hmix=22, htime=2.4)),
    ("Swelling Fifths", "String 3", "Brass 2", dict(b_feet=F5, b_lvl=30, b_av=95, b_ab=80, a_lpf=1500, ab_aa=300, ab_ar=1900, hmix=54, htime=7.0,
        spread=60, tvco=20)),
    # --- motion, ring and machine ---------------------------------------------------------------------------------------------------
    ("Spinner Descent", "Brass 1", "String 4", dict(rmod=46, rspd=46, rdep=70, ratk=900, rdec=5200, b_feet=F4, b_lvl=50, ab_ar=2600, ab_aa=160,
        hmix=62, htime=9.0, emix=22, etime=5, efb=56, spread=70)),
    ("Broken Transmission", "Funky 4", "Harpsi 1", dict(rmod=70, rspd=240, rdep=34, sfn=5, sspd=9, svcf=46, svco=12, b_lvl=44, emix=34,
        etime=1, efb=62, hmix=30, htime=3.0)),
    ("Random Lattice", "Funky 1", "Guitar 2", dict(sfn=5, sspd=8, svcf=62, svco=0, ab_sus=70, ab_ar=500, a_al=1.0, emix=36, etime=3, efb=56, hmix=44,
        htime=5.0, spread=75, cdep=30)),
    ("Helicopter Fog", "Brass 2", "String 3", dict(sfn=1, sspd=11, svca=88, svcf=26, a_feet=F16, ab_aa=900, ab_ar=3200, a_noise=34, rmod=18, rspd=33,
        hmix=64, htime=11, tspd=30)),
    ("Machine Tremor", "Funky 3", "Bass", dict(sfn=3, sspd=6.5, svcf=52, svca=40, ab_feet=F16, ab_ar=300, a_sus=80, b_sus=80, drive=62, hmix=18,
        htime=2.0, emix=14, etime=2)),
    ("Siren District", "Brass 3", "Brass 1", dict(svco=74, sspd=0.32, gtime=2.0, ab_aa=300, ab_ar=2400, hmix=62, htime=9.0, emix=24, etime=5, efb=54,
        detune=12)),
    # --- cinema ----------------------------------------------------------------------------------------------------------------------
    ("Opening Titles", "Brass 2", "String 3", dict(a_feet=F16, b_feet=F16, a_lpf=300, a_al=2.8, a_il=3.0, a_fa=1100, a_fd=7000, ab_fr=2400, b_lpf=800,
        ab_aa=260, ab_ar=3400, hmix=68, htime=12, htone=44, hpre=70, drift=65, spread=60, detune=-9, a_ab=74)),
    ("Blue Hour Theme", "Flute", "Brass 2", dict(voices=0, b_lpf=380, b_al=1.4, b_fa=300, b_lvl=62, ab_ar=1400, hmix=60, htime=8.0, emix=24, etime=5,
        efb=40, tvco=34, cdep=24)),
    ("Orbital Elevator", "String 4", "Brass 1", dict(a_feet=F4, a_lvl=46, b_il=4, b_al=2.4, b_fa=2400, b_fd=9000, ab_aa=900, ab_ar=4600, hmix=66,
        htime=14, svcf=12, sspd=0.18, spread=75, cdep=44)),
    ("Dust And Copper", "Brass 1", "Organ 1", dict(b_feet=F16, b_lvl=48, a_noise=10, a_lpf=520, a_hpf=70, drive=66, drift=90, hmix=40, htime=4.0,
        htone=34, cdep=28, emix=10, etime=4, etone=20)),
    ("Last Transmission", "E Piano", "String 3", dict(b_aa=1400, b_ar=3600, b_lvl=56, b_lpf=1100, a_ar=900, a_ad=3400, hmix=64, htime=11, emix=28,
        etime=5, efb=52, etone=34, spread=60)),
    ("Umbrella Crowd", "Brass 1", "Brass 2", dict(a_feet=F8, b_feet=F4, b_lvl=44, ab_fa=700, ab_fd=2400, ab_il=3.4, ab_aa=240, ab_ar=1900, hmix=58,
        htime=7.0, emix=18, etime=3, efb=48, spread=80, lpan=60, detune=7)),
    ("Two Synths Init", "Panel", "Panel", dict()),
]


def resolve(entry):
    name, t1, t2, ch = entry
    vals = {}
    ch = dict(ch)
    # A layer may borrow a tone of the other list; its values are then written out one by one.
    i1, i2 = (panel.TONES_I.index(t1) if t1 in TONES[0] else None), (panel.TONES_II.index(t2) if t2 in TONES[1] else None)
    if i1 is None:
        vals.update({"a_" + k: v for k, v in TONES[1][t1].items()})
        i1 = 0
    if i2 is None:
        vals.update({"b_" + k: v for k, v in TONES[0][t2].items()})
        i2 = 0
    for k, v in ch.items():
        if v is None:
            continue
        ks = ["a_" + k[3:], "b_" + k[3:]] if k.startswith("ab_") else [k]
        for q in ks:
            q = q[:2] + "as" if q in ("a_sus", "b_sus") else q
            assert q in P, (name, q)
            lo, hi = P[q][3], P[q][4]
            assert lo <= v <= hi, (name, q, v)
            vals[q] = v
    return name, i1, i2, vals


def main():
    lev = HERE / "bank_levels.json"
    trims = json.loads(lev.read_text()) if lev.exists() and "--no-level" not in sys.argv else {}
    names = [e[0] for e in PROGRAMS]
    assert len(set(names)) == len(names) and all(len(n) <= 24 for n in names), "program names"
    out = ["// Generated by tools/bank.py - do not hand-edit.", "#pragma once", '#include "bz_params.h"', "", "namespace bz {",
           "// Tone selectors: what a tab writes into its layer (Feet, the first control, is left alone).",
           "constexpr float kTone[2][kTones][LayerCount] = {"]
    for side in TONES:
        out.append("  {")
        for name, t in side.items():
            out.append("    {" + ", ".join("%.4ff" % float(t.get(k, 1)) for k in KEYS) + "},  // " + name)
        out.append("  },")
    out += ["};", "struct ProgramValue { int id; float v; };",
            "struct Program { const char* name; int tone1, tone2; const ProgramValue* set; int count; };"]
    rows = []
    for n, e in enumerate(PROGRAMS):
        name, i1, i2, vals = resolve(e)
        vals["volume"] = max(-40.0, min(6.0, round(-6.0 + trims.get(name, 0.0), 1)))
        out.append("constexpr ProgramValue kSet%d[] = {%s};" % (n, ", ".join("{k_%s, %.4ff}" % (k, v) for k, v in vals.items())))
        rows.append('    {"%s", %d, %d, kSet%d, %d},' % (name, i1, i2, n, len(vals)))
    out += ["constexpr Program kPrograms[] = {"] + rows + ["};", "constexpr int kProgramCount = %d;" % len(rows), "} // namespace bz"]
    (HERE.parent / "src/bz_bank.h").write_text("\n".join(out) + "\n", encoding="utf-8")
    print("bank: %d programs, %d tones, %d trims" % (len(rows), len(TONES[0]) + len(TONES[1]) - 2, len(trims)))


if __name__ == "__main__":
    main()
