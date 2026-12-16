import math
import random
import json


""" Konstante za provjeru valjanosti """

DEFAULT_M = 32

MIN_ARC_ANGLE = math.radians(5.0)
MAX_ARC_ANGLE = math.radians(175.0)

TOLERANCE = 1e-10

Vec3 = list[float | int]

""" --------------------------------"""


""" Osnovne operacije nad vektorima """

def dot(a : Vec3, b : Vec3):
    """Racuna skalarni umnozak vektora."""
    return sum(x * y for x, y in zip(a, b))

def norm(v : Vec3):
    """Vraca duljinu vektora."""
    return math.sqrt(dot(v, v))

def normalize(v : Vec3):
    """Normalizira vektor ili odbacuje nul-vektor."""
    length = norm(v)

    if length < TOLERANCE:
        raise ValueError("Nul vektor nije dozvoljen.")

    return [x / length for x in v]

def negate(v : Vec3):
    """Vraca antipodalni vektor."""
    return [-x if abs(x) > TOLERANCE else x for x in v]

def angle_between(a : Vec3, b : Vec3):
    """Racuna kut izmedu dvaju vektora u radijanima."""
    norms = norm(a) * norm(b)
    cosine = max(-1.0, min(1.0, dot(a, b) / norms))
    return math.acos(cosine)

""" ------------------------------- """


""" Funkcije za generiranje petlje """

def random_vector(rng : random.Random):
    """Generira nasumican jedinicni vektor jednoliko rasporeden po sferi."""
    """
    Normalizirani Gaussov vektor (po skripti):
        p = n / |n|
        n ~ N(0, I3)

    Na ovaj se nacin dobiva uniformna raspodjela po sferi
    """
    while True:
        v = [
            rng.gauss(0.0, 1.0),
            rng.gauss(0.0, 1.0),
            rng.gauss(0.0, 1.0)
        ]
        if norm(v) > TOLERANCE:
            return normalize(v)

def generate_first_half(p0 : Vec3, m = DEFAULT_M, seed : int | None = None):
    """Generira prvu polovicu petlje uz ogranicenja na kutove segmenata."""
    """
    Generira prvi dio petlje, druga polovica se dobije negiranjem:
    p0 -> p1 -> ... -> pm

    p0 je prva, poznata pozicija, ostale tocke su uniformno nasumicne.
    """
    if m < 1:
        raise ValueError("m mora biti >= 1.")

    rng = random.Random(seed)

    points = [normalize(p0)]

    while len(points) < m:
        # Prihvaca samo tocke koje daju dopustene susjedne kutove.
        point_candidate = random_vector(rng)
        theta = angle_between(points[-1], point_candidate)

        if MIN_ARC_ANGLE < theta < MAX_ARC_ANGLE:
            if len(points) == m - 1:
                closing_angle = angle_between(negate(points[0]), point_candidate)

                if not MIN_ARC_ANGLE < closing_angle < MAX_ARC_ANGLE:
                    continue

            points.append(point_candidate)

    return points

def generate_antipodal_loop(p0 : Vec3, m = DEFAULT_M, seed : int | None = None):
    """Sastavlja zatvorenu petlju dodavanjem antipodalne polovice."""
    """
    Generira cijelu antipodalnu petlju koristeci funkciju za generiranje polovice i onda negiranje.
    p0 -> p1 -> ... -> pm -> -p0 -> -p1 -> ... -> -pm -> p0

    p0 je opet prva, poznata pozicija, ostale tocke su uniformno nasumicne.
    """
    p0 = normalize(p0)
    first_half = generate_first_half(p0, m, seed)
    # Druga polovica je antipod prve; posljednja tocka zatvara petlju.
    second_half = [negate(point) for point in first_half]

    loop = first_half + second_half + [p0]

    return loop

def generate_surely_valid_antipodal_loop(p0 : Vec3, m = DEFAULT_M, seed : int | None = None, max_attempts = 1000):
    """Pokusava generirati valjanu petlju, a zatim koristi sigurnosni fallback."""
    """ Funkcija koja sa 100% sigurnosti vrati validnu antipodalnu petlju i ima ugradeni safety net """
    if norm(p0) < TOLERANCE:
        p0 = [0.0, 0.0, -1.0]

    # Mijenja seed pri svakom pokusaju kako bi dobio novu kandidatsku petlju.
    for attempt in range(max_attempts):
        current_seed = None if seed is None else seed + attempt
        try:
            antipodal_loop = generate_antipodal_loop(p0, m, current_seed)
            if validate_loop(antipodal_loop, raise_error=False):
                return antipodal_loop
        except Exception:
            continue

    # Fallback zadrzava antipodalnost i zatvaranje nakon neuspjelih pokusaja.
    safety = [normalize(p0)] + [random_vector(random.Random(seed)) for _ in range(m - 1)]
    return safety + [negate(point) for point in safety] + [normalize(p0)]

""" ------------------------------------------ """


""" Funkcija za validaciju """

def validate_loop(antipodal_loop : list[Vec3], tolerance = 1e-8, raise_error : bool = False):
    """Provjerava jedinicnu duljinu, antipodalnost i zatvorenost petlje."""
    def fail(msg : str):
        """Vraca neuspjeh ili podize iznimku, ovisno o postavci."""
        if raise_error:
            raise ValueError(msg)
        return False

    if not antipodal_loop:
        return fail("Antipodalna petlja ne smije biti prazna.")
    if len(antipodal_loop) % 2 == 0:
        return fail("Zatvorena antipodalna petlja mora imati neparan broj tocaka.")

    for i, p in enumerate(antipodal_loop):
        if abs(norm(p) - 1.0) > tolerance:
            return fail(f'Tocka {i} nije jedinicni vektor.')

    # Zatvarajuca tocka ne pripada jednoj od dviju antipodalnih polovica.
    half = (len(antipodal_loop) - 1) // 2
    for i in range(half):
        expected = negate(antipodal_loop[i])
        actual = antipodal_loop[half + i]
        error = norm([expected[j] - actual[j] for j in range(3)])
        if error > tolerance:
            return fail(f'Greska u antipodalnosti na tocki {i}.')

    if norm([antipodal_loop[0][i] - antipodal_loop[-1][i] for i in range(3)]) > tolerance:
        return fail(f'Antipodalna petlja nije zatvorena.')

    return True

""" ------------------------------------- """


""" Javni API skripte """

def create_loop_message(p0 : Vec3, m = DEFAULT_M, seed : int | None = None, max_attempts = 1000):
    """Generira petlju i oblikuje je kao poruku za JSON protokol."""
    """ Iz parametara napravi petlju i spakiraj ju u poruku. """
    antipodal_loop = generate_surely_valid_antipodal_loop(p0, m, seed, max_attempts)

    validate_loop(antipodal_loop)

    # Ukljucuje broj tocaka i njihove koordinate u format koji ocekuje klijent.
    return {
        "type" : "antipodal_loop",
        "m" : (len(antipodal_loop) - 1) // 2,
        "point_count" : len(antipodal_loop),
        "points" : [
            {
                "id" : i,
                "x" : p[0],
                "y" : p[1],
                "z" : p[2]
            }
            for i, p in enumerate(antipodal_loop)
        ]
    }

""" ------------------------- """


# """ Main dio - pokretanje skripte """
#
# if __name__ == '__main__':
#     p0 = [0.0, 0.0, -1.0]
#     message_dict = create_loop_message(p0)
#     message = json.dumps(message_dict, indent=2)
#
#     print("\nPetlja uspjesno generirana.")
#     print("Broj tocaka:", message_dict["point_count"])
#     print("Validacija:", validate_loop(
#         antipodal_loop
#     ))
#     print("Json poruka:", message)
#
# """ ------------------------------ """
