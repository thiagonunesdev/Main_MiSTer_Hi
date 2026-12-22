#include "fe_text.h"

#include <string.h>
#include <atomic>
#include <map>

static std::atomic<int> language{FE_ENGLISH};

static const char *names[FE_LANGUAGES] = { "English", "Português" };

// The same texts in the order of the languages
static const char *texts[][FE_LANGUAGES] =
{
	// main menu
	{ "Continue", "Continuar" },
	{ "Search", "Buscar" },
	{ "Filter", "Filtrar" },
	{ "Random game", "Jogo aleatório" },
	{ "My lists", "Minhas listas" },
	{ "Recent", "Recentes" },
	{ "Screenshots", "Capturas de tela" },
	{ "Scripts", "Scripts" },
	{ "Settings", "Configurações" },
	{ "Arcade", "Arcade" },
	{ "Computer", "Computadores" },
	{ "Console", "Consoles" },
	{ "Favorites", "Favoritos" },
	{ "Other", "Outros" },
	{ "Utility", "Utilitários" },
	{ "Find a game by its name", "Ache um jogo pelo nome" },
	{ "Games by genre, year, players", "Por gênero, ano, jogadores" },
	{ "Most played, collections", "Mais jogados e coleções" },
	{ "Cores and games used lately", "Cores e jogos usados antes" },
	{ "The pictures you have taken", "As imagens que você tirou" },
	{ "Update and other tools", "Atualização e ferramentas" },
	{ "Storage, controllers, reboot", "Controles, disco, reiniciar" },
	{ "Language, covers and more", "Idioma, capas e mais" },
	{ "Reading the games...", "Lendo os jogos..." },
	{ "Reading the arcade games...", "Lendo os jogos de arcade..." },
	{ "Only this first time", "Só nesta primeira vez" },
	{ "%d games", "%d jogos" },
	{ "%d game", "%d jogo" },
	{ "%d items", "%d itens" },
	{ "%d item", "%d item" },
	{ "No games found", "Nenhum jogo encontrado" },
	{ "Nothing found", "Nada encontrado" },
	{ "Write part of a name", "Escreva parte do nome" },
	{ "Left or right for another one", "Esquerda ou direita: outro" },
	{ "No network", "Sem rede" },
	{ "No artwork", "Sem capa" },
	{ "No files!", "Nenhum arquivo!" },
	{ "No name", "Sem nome" },
	{ "Open folder", "Abrir pasta" },
	{ "Start", "Iniciar" },
	{ "Open without a game", "Abrir sem jogo" },
	{ "Back to previous folder", "Voltar" },
	{ "Favorite", "Favorito" },
	{ "Collection", "Coleção" },
	// facts; at most seven letters
	{ "Year", "Ano" },
	{ "Maker", "Editora" },
	{ "Studio", "Estúdio" },
	{ "Genre", "Gênero" },
	{ "Players", "Jogador" },
	{ "Region", "Região" },
	{ "Version", "Versão" },
	{ "Lang.", "Idioma" },
	{ "Played", "Tempo" },
	{ "Last", "Última" },
	{ "Date", "Data" },
	{ "System", "Sistema" },
	{ "Unlicensed", "Sem licença" },
	{ "Translation", "Tradução" },
	{ "USA", "EUA" }, { "Europe", "Europa" }, { "Japan", "Japão" }, { "World", "Mundo" }, { "Brazil", "Brasil" }, { "Korea", "Coreia" },
	{ "Asia", "Ásia" }, { "Australia", "Austrália" }, { "Canada", "Canadá" }, { "France", "França" }, { "Germany", "Alemanha" },
	{ "Spain", "Espanha" }, { "Italy", "Itália" }, { "Netherlands", "Holanda" }, { "Sweden", "Suécia" }, { "UK", "Reino Unido" }, { "Russia", "Rússia" },
	// header
	{ "Sun", "Dom" }, { "Mon", "Seg" }, { "Tue", "Ter" }, { "Wed", "Qua" }, { "Thu", "Qui" }, { "Fri", "Sex" }, { "Sat", "Sáb" },
	{ "Jan", "Jan" }, { "Feb", "Fev" }, { "Mar", "Mar" }, { "Apr", "Abr" }, { "May", "Mai" }, { "Jun", "Jun" },
	{ "Jul", "Jul" }, { "Aug", "Ago" }, { "Sep", "Set" }, { "Oct", "Out" }, { "Nov", "Nov" }, { "Dec", "Dez" },
	// keyboard
	{ "Search: ", "Buscar: " },
	{ "Name: ", "Nome: " },
	{ "DEL", "DEL" },
	{ "SPACE", "ESPAÇO" },
	{ "OK", "OK" },
	// filter
	{ "All", "Todos" },
	{ "Order", "Ordem" },
	{ "Name", "Nome" },
	{ "Most played", "Mais jogados" },
	{ "1 player", "1 jogador" },
	{ "2 or more", "2 ou mais" },
	{ "3 or more", "3 ou mais" },
	{ "4 or more", "4 ou mais" },
	{ "%d to %d", "%d a %d" },
	{ "Action", "Ação" },
	{ "Adventure", "Aventura" },
	{ "Beat'em up", "Briga de rua" },
	{ "Board and cards", "Tabuleiro, cartas" },
	{ "Educational", "Educativo" },
	{ "Fighting", "Luta" },
	{ "Music", "Música" },
	{ "Pinball", "Pinball" },
	{ "Platform", "Plataforma" },
	{ "Puzzle", "Quebra-cabeça" },
	{ "Racing", "Corrida" },
	{ "Role-playing", "RPG" },
	{ "Shooter", "Tiro" },
	{ "Simulation", "Simulação" },
	{ "Sports", "Esporte" },
	{ "Strategy", "Estratégia" },
	{ "Role-playing (RPG)", "RPG" }, { "Shoot'em Up", "Tiro" }, { "Beat'em Up", "Briga de rua" }, { "Board", "Tabuleiro" }, { "Card", "Cartas" },
	{ "Gambling", "Apostas" }, { "Basketball", "Basquete" }, { "Football", "Futebol" }, { "Boxing", "Boxe" }, { "Wrestling", "Luta livre" }, { "Tennis", "Tênis" },
	{ "Compilation", "Coletânea" }, { "Various", "Vários" }, { "Dancing", "Dança" }, { "Mini Games", "Minijogos" }, { "Lightgun Shooter", "Tiro com pistola" }, { "Gun", "Tiro com pistola" },
	{ "Survival Horror", "Terror" }, { "Hunting and Fishing", "Caça e pesca" }, { "Sports with Animals", "Esporte com animais" }, { "Maze", "Labirinto" },
	// lists
	{ "The games you have spent the most time with.", "Os jogos em que você passou mais tempo." },
	{ "Play a game for a minute and it will be here.", "Jogue por um minuto e o jogo aparece aqui." },
	{ "To make a collection, press X on a game in any list.", "Para criar uma coleção, aperte X em um jogo de qualquer lista." },
	{ "X: delete the collection", "X: apagar a coleção" },
	{ "Press X again to delete this collection. The games stay.", "Aperte X de novo para apagar esta coleção. Os jogos continuam no cartão." },
	{ "New collection...", "Nova coleção..." },
	{ "Collections", "Coleções" },
	{ "No screenshots yet", "Nenhuma captura ainda" },
	{ "Open the menu during a game and choose Screenshot.", "Durante um jogo, abra o menu e escolha Screenshot." },
	// options
	{ "Language", "Idioma" },
	{ "Show the IP address", "Mostrar o endereço IP" },
	{ "Start in", "Iniciar em" },
	{ "Main menu", "Menu" },
	{ "Last list", "Última lista" },
	{ "Download covers", "Baixar capas" },
	{ "On", "Sim" },
	{ "Off", "Não" },
	{ "The language of these screens. The menus of the cores and the system settings are always in English.", "O idioma destas telas. Os menus dos cores e as configurações do sistema são sempre em inglês." },
	{ "The address of the MiSTer in your network, at the top of the main menu.", "O endereço do MiSTer na sua rede, no alto do menu principal." },
	{ "What opens first: the main menu, or the list with the game you played last.", "O que abre primeiro: o menu principal ou a lista do último jogo que você jogou." },
	{ "Gets missing covers from the libretro project, as RetroArch does. Yours are never replaced. About 0.4 MB each. It stops during games.", "Busca as capas que faltam no projeto libretro, como o RetroArch. As suas nunca são trocadas. Cerca de 0,4 MB cada. Para durante os jogos." },
	{ "Looking for missing covers", "Procurando capas que faltam" },
	{ "%d to go", "Faltam %d" },
	{ "%d downloaded", "%d baixadas" },
	{ "Nothing left to download", "Nada mais para baixar" },
	{ "No connection. It will try again", "Sem conexão. Vai tentar de novo" },
	{ "The server is busy. It will try again", "Servidor ocupado. Vai tentar de novo" },
	{ "Stopped: less than 1 GB free on the card", "Parado: menos de 1 GB livre no cartão" },
	{ "Paused", "Em pausa" },
};

void fe_language_set(int n) { language = n >= 0 && n < FE_LANGUAGES ? n : (int)FE_ENGLISH; }
int fe_language() { return language; }
const char *fe_language_name(int n) { return n >= 0 && n < FE_LANGUAGES ? names[n] : names[0]; }

const char *tr(const char *s)
{
	struct Less { bool operator()(const char *a, const char *b) const { return strcmp(a, b) < 0; } };
	static const std::map<const char*, const char* const*, Less> index = []
	{
		std::map<const char*, const char* const*, Less> m;
		for (auto &t : texts) m[t[0]] = t;
		return m;
	}();
	const int l = language;
	if (l == FE_ENGLISH) return s;
	auto i = index.find(s);
	return i == index.end() || !i->second[l] ? s : i->second[l];
}

std::string tr_list(const std::string &s, const char *between)
{
	std::string o;
	const size_t gap = strlen(between);
	for (size_t p = 0; p <= s.size();)
	{
		const size_t e = std::min(s.size(), s.find(between, p));
		o += (o.empty() ? "" : between) + std::string(tr(s.substr(p, e - p).c_str()));
		p = e + gap;
	}
	return o;
}
