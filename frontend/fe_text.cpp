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
	{ "Read the files of the docs folder", "Leia os arquivos da pasta docs" },
	{ "L, R: page. Start, Select: zoom", "L, R: página. Start, Select: zoom" },
	{ "Manuals and PDF", "Manuais e PDF" },
	{ "Library", "Biblioteca" },
	{ "Systems", "Sistemas" },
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
	{ "Options", "Opções" },
	{ "Manual", "Manual" },
	{ "Read the manual", "Ler o manual" },
	{ "press X", "aperte X" },
	{ "This PDF uses JPEG 2000, a heavy format for the MiSTer.", "Este PDF usa JPEG 2000, um formato pesado para o MiSTer." },
	{ "Each page may take some seconds. PDFs in ordinary JPEG are quicker.", "Cada página pode levar alguns segundos. PDF em JPEG comum abre mais rápido." },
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
	{ "To make a collection, press X on a game in any list, then Collections.", "Para criar uma coleção, aperte X em um jogo de qualquer lista e escolha Coleções." },
	{ "X: delete the collection", "X: apagar a coleção" },
	{ "Press X again to delete this collection. The games stay.", "Aperte X de novo para apagar esta coleção. Os jogos continuam no cartão." },
	{ "New collection...", "Nova coleção..." },
	{ "Collections", "Coleções" },
	{ "X: delete", "X: apagar" },
	{ "Delete? X: yes  B: no", "Apagar? X: sim  B: não" },
	{ "X: clear  Y: this row", "X: limpar  Y: a linha" },
	{ "No screenshots yet", "Nenhuma captura ainda" },
	{ "Open the menu during a game and choose Screenshot.", "Durante um jogo, abra o menu e escolha Screenshot." },
	// options
	{ "Language", "Idioma" },
	{ "Show the IP address", "Mostrar o endereço IP" },
	{ "Start in", "Iniciar em" },
	{ "Main menu", "Menu" },
	{ "Last list", "Última lista" },
	{ "Download pictures", "Baixar imagens" },
	{ "Cover", "Capa" },
	{ "Game screen", "Tela do jogo" },
	{ "On", "Sim" },
	{ "Off", "Não" },
	{ "Mute", "Mudo" },
	{ "Controllers", "Controles" },
	{ "Joypad buttons", "Botões do controle" },
	{ "Keyboard", "Teclado" },
	{ "Recent Cores", "Recentes" },
	{ "Recent Files", "Recentes" },
	{ "Define buttons", "Definir botões" },
	{ "Config", "Configuração" },
	{ "Warning!!!", "Atenção" },
	{ "BT Pairing", "Bluetooth" },
	{ "Help", "Ajuda" },
	{ "Mouse buttons", "Botões do mouse" },
	{ "Forget the buttons", "Apagar os botões" },
	{ "Games are on", "Jogos no" },
	{ "SD card", "Cartão SD" },
	{ "Restart", "Reiniciar" },
	{ "OK again: yes", "OK de novo: sim" },
	{ "Press A to restart", "Aperte A para reiniciar" },
	{ "Press A again to restart", "Aperte A de novo para reiniciar" },
	{ "Start: search", "Start: buscar" },
	{ "Start: all", "Start: todos" },
	{ "Nothing found here. Start: all the consoles", "Nada encontrado aqui. Start: todos os consoles" },
	{ "Left and right. OK: mute", "Esquerda e direita. OK: mudo" },
	{ "Of these screens. The menus of the cores stay in English", "Destas telas. Os menus dos cores ficam em inglês" },
	{ "The main menu, or the list with the game you played last", "O menu principal ou a lista do último jogo" },
	{ "From the libretro project, when the cursor stops on a game without one", "Do projeto libretro, quando o cursor para em um jogo sem imagem" },
	{ "The address in your network, at the top of the menu", "O endereço na sua rede, no alto do menu" },
	{ "Tell the MiSTer which button is which", "Diga ao MiSTer qual botão é qual" },
	{ "Give a key the place of another one", "Troque uma tecla por outra" },
	{ "Joypad and mouse as they were at first", "Controle e mouse como eram no início" },
	{ "The MiSTer starts again after the change", "O MiSTer reinicia depois da troca" },
	{ "No USB disk is connected", "Nenhum disco USB conectado" },
	{ "The file of this game was not found", "O arquivo deste jogo não foi encontrado" },
	{ "Several games in this zip. Open it in the folder of its console", "Este zip tem vários jogos. Abra na pasta do console" },
	{ "This could not be saved on the card", "Não foi possível salvar no cartão" },
	{ "This could not be deleted", "Não foi possível apagar" },
	{ "Global volume", "Volume geral" },
	{ "Core volume", "Volume do core" },
	{ "Of this menu. Each core keeps its own, in its menu during the game", "Deste menu. Cada core guarda o seu, no menu durante o jogo" },
	{ "Left and right to choose, if you have more than one", "Esquerda e direita escolhem, se houver mais de um" },
	{ "OK to use it. The menu starts again", "OK para usar. O menu reinicia" },
	{ "OK to use it. It opens the official menu of the MiSTer until it is turned off", "OK para usar. Abre o menu oficial do MiSTer até desligar" },
	{ "Information", "Informações" },
	{ "Only the menu", "Só o menu" },
	{ "Everything", "Completo" },
	{ "Quick, the system stays on. Left and right to choose", "Rápido, o sistema fica ligado. Esquerda e direita escolhem" },
	{ "The whole system, as when the power comes on. Left and right to choose", "O sistema todo, como ao ligar. Esquerda e direita escolhem" },
	{ "Show icons", "Mostrar ícones" },
	{ "Beside the entries of the main menu", "Ao lado das opções do menu principal" },
	{ "Opacity of the menu", "Opacidade do menu" },
	{ "Less shows more of the wallpaper. More is easier to read", "Menos mostra mais o papel de parede. Mais facilita a leitura" },
	{ "Width of the menu", "Largura do menu" },
	{ "Less shows more of the wallpaper. The least still has room for all", "Menos mostra mais o papel de parede. Na menor ainda cabe tudo" },
	{ "Cable", "Cabo" },
	{ "Battery", "Bateria" },
	{ "of", "de" },
	{ "USB disk", "Disco USB" },
	{ "%.1f GB free", "%.1f GB livres" },
	{ "Downloading...", "Baixando..." },
	{ "%d downloaded", "%d baixadas" },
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
