#include "ha/RoomPicture.h"

#include <algorithm>
#include <cstdint>
#include <initializer_list>
#include <string>

namespace Home
{

namespace
{
struct Words
{
    std::string_view picture;
    // Small letters, without accents. One of five letters or more counts
    // inside a longer word too, as in "Schlafzimmer"; a shorter one is a word
    // of its own.
    std::initializer_list<std::string_view> words;
};

// The first that fits: a "kids bedroom" is the kids', a "cuarto de bano" no
// bedroom.
const Words kWords[] = {
    { "toilet", { "toilet", "wc", "aseo", "cloakroom", "powder", "lavabo" } },
    { "bath",
      { "bath", "bathroom", "shower", "ensuite", "bano", "ducha", "badezimmer", "bad", "salle de bain", "bagno",
        "banheiro", "badkamer" } },
    { "kids",
      { "kids", "kid", "child", "children", "nursery", "baby", "playroom", "ninos", "nino", "nina", "infantil", "bebe",
        "kinder", "enfant", "bambini", "crianca" } },
    { "washer",
      { "laundry", "utility", "lavadero", "lavanderia", "colada", "waschkuche", "hauswirtschaft", "buanderie",
        "wasruimte" } },
    { "dining", { "dining", "comedor", "esszimmer", "salle a manger", "sala da pranzo", "jantar", "eetkamer" } },
    { "kitchen", { "kitchen", "pantry", "cocina", "despensa", "kuche", "cuisine", "cucina", "cozinha", "keuken" } },
    { "gym", { "gym", "fitness", "workout", "gimnasio", "palestra", "ginasio" } },
    { "tv", { "tv", "cinema", "media", "theater", "theatre", "cine", "game", "games", "gaming", "juegos", "kino" } },
    { "sofa",
      { "living", "lounge", "family", "salon", "sala", "wohnzimmer", "sejour", "soggiorno", "salotto", "woonkamer",
        "sitting", "front room" } },
    { "desk",
      { "office", "study", "desk", "studio", "library", "despacho", "oficina", "estudio", "biblioteca", "buro",
        "arbeitszimmer", "bureau", "ufficio", "escritorio", "kantoor" } },
    { "car", { "garage", "carport", "garaje", "cochera", "garagem", "parking", "driveway" } },
    { "terrace",
      { "terrace", "patio", "balcony", "deck", "pool", "terraza", "balcon", "piscina", "terrasse", "balkon", "terrazza",
        "balcone", "terraco", "varanda", "porche", "porch" } },
    { "tree",
      { "garden", "yard", "backyard", "outside", "outdoor", "jardin", "huerto", "exterior", "garten", "giardino",
        "jardim", "tuin" } },
    { "boxes", { "attic",     "storage",     "basement", "cellar", "closet",  "shed",     "loft",     "trastero",
                 "desvan",    "atico",       "sotano",   "bodega", "almacen", "armario",  "vestidor", "keller",
                 "dachboden", "abstellraum", "grenier",  "cave",   "cantina", "soffitta", "sotao",    "zolder" } },
    { "stairs",
      { "stair", "stairs", "landing", "escalera", "escaleras", "treppe", "treppenhaus", "escalier", "scale", "escada",
        "trap" } },
    { "hall", { "hall",    "hallway", "entrance",  "entry",     "entryway", "corridor", "foyer",
                "pasillo", "entrada", "recibidor", "vestibulo", "flur",     "diele",    "eingang",
                "couloir", "entree",  "ingresso",  "corridoio", "corredor", "gang" } },
    { "bed",
      { "bed", "bedroom", "guest", "master", "dormitorio", "habitacion", "alcoba", "cuarto", "invitados",
        "schlafzimmer", "gastezimmer", "chambre", "camera", "quarto", "slaapkamer" } },
};

struct Named
{
    std::string_view picture;
    std::string_view name;
};
constexpr Named kNames[] = {
    { "", "By its name" },    { kNoPicture, "None" },
    { "sofa", "Sofa" },       { "tv", "TV" },
    { "bed", "Bed" },         { "kids", "Toys" },
    { "kitchen", "Kitchen" }, { "dining", "Dining table" },
    { "bath", "Bath" },       { "toilet", "Toilet" },
    { "desk", "Desk" },       { "hall", "Door" },
    { "stairs", "Stairs" },   { "washer", "Washing machine" },
    { "car", "Car" },         { "tree", "Tree" },
    { "terrace", "Parasol" }, { "boxes", "Boxes" },
    { "gym", "Weights" },     { "corner", "Armchair" },
};

// Small letters without accents. Of other writing than western Europe's
// nothing is left but a gap.
std::string Plain(std::string_view text)
{
    // U+00C0 to U+00FF
    constexpr std::string_view kBase = "aaaaaaaceeeeiiiidnooooo ouuuuypsaaaaaaaceeeeiiiidnooooo ouuuuypy";
    static_assert(kBase.size() == 64);
    std::string out;
    for (size_t i = 0; i < text.size(); ++i)
    {
        const auto c = static_cast<uint8_t>(text[i]);
        if (c == 0xC3 && i + 1 < text.size())
        {
            out += kBase[static_cast<uint8_t>(text[++i]) & 0x3F];
        }
        else if (c < 0x80)
        {
            out += static_cast<char>(c >= 'A' && c <= 'Z' ? c + 32 : c);
        }
        else if (c >= 0xC0)
        {
            out += ' ';
        }
    }
    return out;
}

bool Has(std::string_view text, std::string_view word)
{
    constexpr size_t kLong = 5;
    const auto letter = [text](size_t at) { return at < text.size() && text[at] >= 'a' && text[at] <= 'z'; };
    for (size_t at = text.find(word); at != std::string_view::npos; at = text.find(word, at + 1))
    {
        if (word.size() >= kLong || (!(at > 0 && letter(at - 1)) && !letter(at + word.size())))
        {
            return true;
        }
    }
    return false;
}
}

std::string_view PictureFor(std::string_view room)
{
    const std::string name = Plain(room);
    for (const Words& kind : kWords)
    {
        if (std::ranges::any_of(kind.words, [&name](std::string_view word) { return Has(name, word); }))
        {
            return kind.picture;
        }
    }
    return "corner";
}

std::string_view PictureOf(std::string_view picked, std::string_view room)
{
    if (picked == kNoPicture)
    {
        return {};
    }
    const auto known = std::ranges::find(kRoomPictures, picked);
    return known != kRoomPictures.end() ? *known : PictureFor(room);
}

std::string_view PictureName(std::string_view picked)
{
    const auto known = std::ranges::find(kNames, picked, &Named::picture);
    return known != std::end(kNames) ? known->name : kNames[0].name;
}

}
