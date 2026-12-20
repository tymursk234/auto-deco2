#include <Geode/Geode.hpp>
#include <Geode/modify/EditorPauseLayer.hpp>
#include <Geode/ui/Popup.hpp>
#include <Geode/ui/TextInput.hpp>
#include <Geode/utils/web.hpp>
#include <Geode/utils/async.hpp>
#include <algorithm>
#include <set>
#include <sstream>

using namespace geode::prelude;

// ---------------------------------------------------------------------------
// Gotowe style: nazwa, tekstura przycisku, opis dla AI, paleta kolorów
// ---------------------------------------------------------------------------
struct StylePreset {
	char const* name;
	char const* texture;
	char const* desc;
	ccColor3B pal[4];
};

static const StylePreset STYLES[] = {
	{"Neon", "GJ_button_02.png",
	 "Neonowy styl: cienkie, jasne elementy wzdłuż krawędzi i w tle, duży kontrast, regularny rytm, symetria.",
	 {{0, 240, 255}, {255, 0, 200}, {20, 20, 60}, {255, 255, 255}}},
	{"Cyberpunk", "GJ_button_05.png",
	 "Cyberpunk: gęste, zróżnicowane wysokością słupy i bloki jak sylwetki miasta w tle, kilka warstw głębi.",
	 {{160, 0, 255}, {255, 40, 120}, {255, 220, 0}, {10, 10, 30}}},
	{"Ogien", "GJ_button_03.png",
	 "Ogień i lawa: nieregularne, ostre kształty rosnące od dołu, częstsze przy podłodze, rzadsze wyżej.",
	 {{255, 60, 0}, {255, 160, 0}, {255, 230, 80}, {40, 0, 0}}},
	{"Lod", "GJ_button_02.png",
	 "Lód: kryształy i sople zwisające z sufitu i rosnące z podłogi, chłodny, czysty, powtarzalny wzór.",
	 {{120, 220, 255}, {200, 245, 255}, {40, 100, 200}, {10, 20, 60}}},
	{"Kosmos", "GJ_button_05.png",
	 "Kosmos: rzadko rozsiane małe elementy jak gwiazdy, kilka większych jak planety, dużo pustej przestrzeni.",
	 {{20, 0, 60}, {120, 60, 255}, {255, 255, 255}, {255, 150, 220}}},
	{"Natura", "GJ_button_01.png",
	 "Natura: organiczne, miękkie skupiska przy podłodze jak trawa i krzaki, spokojny i równomierny rytm.",
	 {{40, 160, 60}, {120, 220, 90}, {120, 80, 40}, {200, 240, 255}}},
	{"Minimal", "GJ_button_04.png",
	 "Minimalizm: bardzo mało elementów, czyste linie, symetria, dużo wolnego miejsca, wszystko wyrównane do siatki.",
	 {{240, 240, 240}, {160, 160, 160}, {60, 60, 60}, {0, 0, 0}}},
	{"Retro", "GJ_button_06.png",
	 "Retro/pikselowy: kwadratowe elementy ułożone jak piksele w prostych wzorach, schodki i szachownice.",
	 {{255, 200, 0}, {255, 80, 80}, {80, 200, 255}, {30, 30, 50}}},
};
static constexpr int STYLE_COUNT = sizeof(STYLES) / sizeof(STYLES[0]);

static char const* DENSITY_NAMES[] = {"Mala", "Srednia", "Duza"};
static int const DENSITY_COUNTS[] = {80, 160, 300};

static std::set<int> parseIds(std::string const& s) {
	std::set<int> out;
	std::stringstream ss(s);
	std::string tok;
	while (std::getline(ss, tok, ',')) {
		if (auto n = numFromString<int>(tok); n.isOk()) out.insert(n.unwrap());
	}
	return out;
}

// ---------------------------------------------------------------------------
// Okno dekoracji
// ---------------------------------------------------------------------------
class DecoPopup : public Popup {
protected:
	TextInput* m_input = nullptr;
	CCMenuItemSpriteExtra* m_goBtn = nullptr;
	CCMenuItemSpriteExtra* m_densityBtn = nullptr;
	CCLabelBMFont* m_info = nullptr;
	CCLayerColor* m_swatch[4] = {};
	int m_style = 0;
	int m_density = 1;
	async::TaskHolder<web::WebResponse> m_holder;

	bool init() {
		if (!Popup::init(400.f, 270.f)) return false;
		this->setTitle("AI Auto Deco");

		m_input = TextInput::create(330.f, "Dodatkowy opis (opcjonalnie)...", "chatFont.fnt");
		m_input->setMaxCharCount(300);
		m_mainLayer->addChildAtPosition(m_input, Anchor::Center, {0.f, 78.f});

		// przyciski stylów, 2 rzędy po 4
		for (int i = 0; i < STYLE_COUNT; i++) {
			auto spr = ButtonSprite::create(STYLES[i].name, "bigFont.fnt", STYLES[i].texture, .55f);
			auto btn = CCMenuItemSpriteExtra::create(spr, this, menu_selector(DecoPopup::onStyle));
			btn->setTag(i);
			float x = 98.f * ((i % 4) - 1.5f);
			float y = (i < 4) ? 36.f : 2.f;
			m_buttonMenu->addChildAtPosition(btn, Anchor::Center, {x, y});
		}

		m_info = CCLabelBMFont::create("", "goldFont.fnt");
		m_info->setScale(.55f);
		m_mainLayer->addChildAtPosition(m_info, Anchor::Center, {-40.f, -32.f});

		for (int i = 0; i < 4; i++) {
			m_swatch[i] = CCLayerColor::create({255, 255, 255, 255}, 14.f, 14.f);
			m_mainLayer->addChildAtPosition(m_swatch[i], Anchor::Center, {95.f + i * 18.f, -39.f});
		}

		auto dSpr = ButtonSprite::create("", "bigFont.fnt", "GJ_button_04.png", .55f);
		m_densityBtn = CCMenuItemSpriteExtra::create(dSpr, this, menu_selector(DecoPopup::onDensity));
		m_buttonMenu->addChildAtPosition(m_densityBtn, Anchor::Center, {-80.f, -78.f});

		auto goSpr = ButtonSprite::create("Dekoruj!", "goldFont.fnt", "GJ_button_01.png", .8f);
		m_goBtn = CCMenuItemSpriteExtra::create(goSpr, this, menu_selector(DecoPopup::onGo));
		m_buttonMenu->addChildAtPosition(m_goBtn, Anchor::Center, {80.f, -78.f});

		auto hint = CCLabelBMFont::create("Zaznacz fragment poziomu, aby udekorowac tylko go", "chatFont.fnt");
		hint->setScale(.6f);
		hint->setOpacity(160);
		m_mainLayer->addChildAtPosition(hint, Anchor::Center, {0.f, -112.f});

		this->refresh();
		return true;
	}

	void refresh() {
		auto const& s = STYLES[m_style];
		m_info->setString(fmt::format("Styl: {}", s.name).c_str());
		for (int i = 0; i < 4; i++) m_swatch[i]->setColor(s.pal[i]);
		static_cast<ButtonSprite*>(m_densityBtn->getNormalImage())
			->setString(fmt::format("Gestosc: {}", DENSITY_NAMES[m_density]).c_str());
	}

	void onStyle(CCObject* sender) {
		m_style = static_cast<CCNode*>(sender)->getTag();
		this->refresh();
	}

	void onDensity(CCObject*) {
		m_density = (m_density + 1) % 3;
		this->refresh();
	}

	void onGo(CCObject*) {
		auto editor = LevelEditorLayer::get();
		if (!editor) return;

		auto key = Mod::get()->getSettingValue<std::string>("api-key");
		if (key.empty()) {
			FLAlertLayer::create("Brak klucza", "Wpisz klucz API w ustawieniach moda.", "OK")->show();
			return;
		}

		// Układ poziomu: zaznaczone obiekty, a jeśli brak - wszystkie.
		std::vector<GameObject*> objs;
		if (auto ui = EditorUI::get()) {
			if (auto sel = ui->getSelectedObjects()) {
				for (auto o : CCArrayExt<GameObject*>(sel)) objs.push_back(o);
			}
		}
		if (objs.empty()) {
			for (auto o : CCArrayExt<GameObject*>(editor->m_objects)) objs.push_back(o);
		}

		std::string layout = "[";
		size_t n = 0;
		for (auto o : objs) {
			if (n >= 400) break;
			if (n++) layout += ",";
			layout += fmt::format("[{},{},{}]", o->m_objectID,
				static_cast<int>(o->getPositionX() / 30.f), static_cast<int>(o->getPositionY() / 30.f));
		}
		layout += "]";

		auto allowed = Mod::get()->getSettingValue<std::string>("allowed-ids");
		auto maxObj = std::min<int64_t>(Mod::get()->getSettingValue<int64_t>("max-objects"), DENSITY_COUNTS[m_density]);
		auto const& st = STYLES[m_style];

		std::string system =
			"Jestes asystentem dekorujacym poziomy Geometry Dash. Dostajesz uklad obiektow jako tablice "
			"[id,x,y] (x,y w jednostkach siatki, 1 jednostka = 1 blok) oraz opis stylu. "
			"Zwroc WYLACZNIE tablice JSON (bez markdown, bez komentarzy) obiektow dekoracyjnych: "
			"[{\"id\":int,\"x\":number,\"y\":number,\"rot\":number,\"scale\":number}]. "
			"Uzywaj tylko ID z listy: " + allowed + ". "
			"Nie umieszczaj dekoracji na miejscach zajetych przez istniejace obiekty ani na trasie gracza. "
			"Maksymalnie " + std::to_string(maxObj) + " obiektow. scale w zakresie 0.3-3. "
			"Rozmieszczaj elementy z rytmem i powtarzalnymi wzorami, tak by wygladalo spojnie.";

		std::string user = fmt::format("Styl: {} - {}\nDodatkowy opis gracza: {}\nUklad: {}",
			st.name, st.desc, m_input->getString(), layout);

		matjson::Value msg;
		msg["role"] = "user";
		msg["content"] = user;
		matjson::Value msgs = matjson::Value::array();
		msgs.push(msg);

		matjson::Value body;
		body["model"] = Mod::get()->getSettingValue<std::string>("model");
		body["max_tokens"] = 8000;
		body["system"] = system;
		body["messages"] = msgs;

		web::WebRequest req;
		req.header("x-api-key", key);
		req.header("anthropic-version", "2023-06-01");
		req.header("content-type", "application/json");
		req.bodyJSON(body);

		m_goBtn->setEnabled(false);
		Notification::create("AI projektuje dekoracje...", NotificationIcon::Loading, 2.f)->show();

		m_holder.spawn(req.post("https://api.anthropic.com/v1/messages"),
			[this](web::WebResponse res) { this->onResponse(res); });
	}

	void onResponse(web::WebResponse& res) {
		m_goBtn->setEnabled(true);
		if (!res.ok()) {
			FLAlertLayer::create("Blad API",
				fmt::format("Kod {}: {}", res.code(), res.string().unwrapOr("")), "OK")->show();
			return;
		}
		auto json = res.json();
		if (json.isErr()) {
			Notification::create("Zla odpowiedz serwera", NotificationIcon::Error)->show();
			return;
		}

		std::string text;
		if (auto content = json.unwrap()["content"].asArray(); content.isOk() && !content.unwrap().empty()) {
			text = content.unwrap()[0]["text"].asString().unwrapOr("");
		}
		auto a = text.find('['), b = text.rfind(']');
		if (a == std::string::npos || b == std::string::npos || b < a) {
			Notification::create("AI nie zwrocilo JSON", NotificationIcon::Error)->show();
			return;
		}
		auto parsed = matjson::parse(text.substr(a, b - a + 1));
		if (parsed.isErr()) {
			Notification::create("Nie udalo sie odczytac JSON", NotificationIcon::Error)->show();
			return;
		}

		auto editor = LevelEditorLayer::get();
		if (!editor) return;

		auto allowed = parseIds(Mod::get()->getSettingValue<std::string>("allowed-ids"));
		auto maxObj = std::min<int64_t>(Mod::get()->getSettingValue<int64_t>("max-objects"), DENSITY_COUNTS[m_density]);
		int placed = 0;

		auto arr = parsed.unwrap().asArray().isOk() ? parsed.unwrap().asArray().unwrap() : std::vector<matjson::Value>{};
		for (auto const& item : arr) {
			if (placed >= maxObj) break;
			int id = static_cast<int>(item["id"].asInt().unwrapOr(0));
			if (!allowed.count(id)) continue; // filtr bezpieczeństwa
			float x = static_cast<float>(item["x"].asDouble().unwrapOr(0)) * 30.f;
			float y = static_cast<float>(item["y"].asDouble().unwrapOr(0)) * 30.f;
			float rot = static_cast<float>(item["rot"].asDouble().unwrapOr(0));
			float sc = std::clamp(static_cast<float>(item["scale"].asDouble().unwrapOr(1)), 0.3f, 3.f);

			auto obj = editor->createObject(id, {x, y}, false);
			if (!obj) continue;
			obj->setRotation(rot);
			obj->setScale(sc);
			placed++;
		}
		Notification::create(fmt::format("Dodano {} obiektow", placed), NotificationIcon::Success)->show();
		this->onClose(nullptr);
	}

public:
	static DecoPopup* create() {
		auto ret = new DecoPopup();
		if (ret->init()) {
			ret->autorelease();
			return ret;
		}
		delete ret;
		return nullptr;
	}
};

// ---------------------------------------------------------------------------
// Przycisk w menu pauzy edytora
// ---------------------------------------------------------------------------
class $modify(AIDecoPause, EditorPauseLayer) {
	bool init(LevelEditorLayer* layer) {
		if (!EditorPauseLayer::init(layer)) return false;
		auto menu = CCMenu::create();
		auto spr = ButtonSprite::create("AI Deco", "goldFont.fnt", "GJ_button_05.png", .8f);
		auto btn = CCMenuItemSpriteExtra::create(spr, this, menu_selector(AIDecoPause::onAIDeco));
		menu->addChild(btn);
		menu->setPosition({75.f, 40.f});
		this->addChild(menu);
		return true;
	}
	void onAIDeco(CCObject*) {
		if (auto p = DecoPopup::create()) p->show();
	}
};
