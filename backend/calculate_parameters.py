import math
import json
from textwrap import indent
from pathlib import Path

""" Ucitavanje parametara potrebnih za racunanje """

PARAMS_FILE = Path(__file__).resolve().parent / "params"
REQUIRED_PARAMS = [
    "g",
    "r_kut",
    "n_max",
    "s_sum",
    "g_cilj_min",
    "g_cilj_max",
    "r_kugla",
    "r_kotac",
    "alpha_kotac",
    "w_acc_max"
]

def load_params(path : str = PARAMS_FILE):
    """ Ucitaj parametre iz datoteke, ocekivani redak u datoteci je 'ime_parametra vrijednost_parametra' """
    params = {}
    with open(path, encoding="utf-8") as f:
        for line_number, line in enumerate(f, start=1):
            line = line.strip()

            if not line or line.startswith("#"):
                continue

            parts = line.split()
            if len(parts) != 2:
                raise ValueError(f"[!] {path}, redak {line_number} krivi format, ocekivano 'ime vrijednost'")

            name, value = parts
            try:
                params[name] = float(value.replace(",", "."))
            except ValueError:
                raise ValueError(f"[!] {path}, redak {line_number}: '{value}' nije broj.")

    missing = [name for name in REQUIRED_PARAMS if name not in params.keys()]
    if missing:
        raise ValueError(f"[!] Nedostaju parametri: {missing}")

    return params

_params = load_params()

g = _params["g"]
r_kut = _params["r_kut"]
n_max = _params["n_max"]
s_sum = _params["s_sum"]
g_cilj_min = _params["g_cilj_min"]
g_cilj_max = _params["g_cilj_max"]
r_kugla = _params["r_kugla"]
r_kotac = _params["r_kotac"]
alpha_kotac = _params["alpha_kotac"]


w_acc_max = _params["w_acc_max"]

if not math.isfinite(w_acc_max) or w_acc_max <= 0.0:
    raise ValueError(
        "w_acc_max mora biti pozitivan konacan broj"
    )


""" --------------------------- """


""" Racunanje trazenih parametara """

def validate_g_cilj(g_cilj : float):
    """ Samo provjerava je li g_cilj u definiranim granicama """
    if not g_cilj_min <= g_cilj <= g_cilj_max:
        raise ValueError(f"[!] g_cilj mora biti izmedu {g_cilj_min} i {g_cilj_max}")

def compute_n_lim(g_cilj : float):
    """ Racuna brzinu vrtnje pri kojoj centrifugalni ostatak[okr/min] sam potrosi cijeli cilj
        n_lim = 30/pi * sqrt(3 * g_cilj * g / (2 * r_kut))
    """
    return 30.0 / math.pi * math.sqrt(3.0 * g_cilj * g / (2.0 * r_kut))


def compute_n_c(g_cilj: float):
    return min(
        n_max,
        compute_n_lim(g_cilj) / math.sqrt(3.0)
    )

def compute_omega_c(g_cilj : float):
    """ Prebacuje n_c u omega_c """
    return 2.0 * math.pi * compute_n_c(g_cilj) / 60.0

def compute_time_estimate(g_cilj : float):
    """ Racuna procijenjeno vrijeme za g_cilj
        t = S / omega_c * (g_cilj - 2/3 * omega_c^2 / g * r_kut)
    """
    omega_c = compute_omega_c(g_cilj)
    residual_centrifugal = (2.0 / 3.0) * omega_c**2 / g * r_kut
    difference = g_cilj - residual_centrifugal

    if difference <= 0.0:
        raise ValueError("[!] Centrifugalni ostatak je veci od cilja, procjena nije moguca")

    return s_sum / (omega_c * difference)

""" ------------------------ """


""" Javni API skripte """


def create_params_message(g_cilj: float):
    """ Iz g_cilj napravi json poruku s brzinom vrtnje i procjenom vremena """
    validate_g_cilj(g_cilj)

    n_c = round(compute_n_c(g_cilj), 5)
    omega_c = round(compute_omega_c(g_cilj), 5)
    residual_centrifugal = round((2.0 / 3.0) * omega_c**2 / g * r_kut, 5)
    time_estimate = round(compute_time_estimate(g_cilj), 5)

    return {
        "type": "params",
        "g_cilj": g_cilj,
        "n_c": n_c,
        "omega_c": omega_c,
        "centrifugal_g": residual_centrifugal,
        "t_estimate_s": time_estimate,
        "r_ball": r_kugla,
        "r_wheel": r_kotac,
        "alpha_wheel": alpha_kotac,
        "w_acc_max": w_acc_max
    }



""" -------------------------- """


# """ Main dio - pokretanje skripte """
#
# if __name__ == '__main__':
#     for g_cilj in (0.01, 0.05):
#         print(json.dumps(create_params_message(g_cilj), indent=2))
#
# """ ----------------------------- """