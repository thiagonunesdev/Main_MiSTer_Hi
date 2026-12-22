# MiSTer Hi (beta)

**[Português](#português)** | **[English](#english)**

---

## Português

Um menu novo para o MiSTer FPGA, com capas e informações dos jogos. Abre ao ligar e também durante o jogo, com o visual do menu original. O programa oficial do MiSTer não é alterado.

**O que tem:**

- Continuar o último jogo, jogo aleatório e busca em todos os consoles e no arcade.
- Filtro por console, gênero, ano e número de jogadores.
- Favoritos, coleções criadas por você e lista dos mais jogados, com o tempo de cada jogo.
- Capas com ano, produtora, gênero e jogadores. As que faltam podem ser baixadas sozinhas, se você ligar a opção.
- Screenshot pelo menu do jogo e galeria para ver as imagens na TV.
- Em português ou inglês.

### Instalar

O MiSTer precisa estar na internet.

1. Baixe [mister_hi_install.sh](https://raw.githubusercontent.com/thiagonunesdev/Main_MiSTer_Hi/db/mister_hi_install.sh) (botão direito, salvar link como).
2. Copie o arquivo para a pasta `Scripts` do cartão.
3. No MiSTer, abra **Scripts** e escolha **mister_hi_install**.
4. Desligue e ligue o MiSTer.

As próximas versões chegam pelo Downloader e pelo update_all, junto com o resto.

### Capas

As capas não vêm no pacote. Para baixar as que faltam, abra **MiSTer Hi** no menu principal e ligue **Baixar capas**. A opção vem desligada. Ligada, ela:

- busca as capas no projeto [libretro-thumbnails](https://github.com/libretro-thumbnails), o mesmo do RetroArch, direto do GitHub;
- nunca troca uma capa sua;
- só trabalha no menu principal e para quando um jogo ou um script começa;
- usa cerca de 0,4 MB por capa e para quando o cartão tem menos de 1 GB livre.

Para usar as suas, coloque em:

- `covers/<console>/<nome do jogo>.png`, por exemplo `covers/SNES/Chrono Trigger (USA).png`. O nome do console é o da pasta em `games`.
- `covers/Mame/<nome curto>.png` para o arcade, por exemplo `covers/Mame/ffight.png`.

`.jpg` também serve. Sem capa, aparece a foto do console.

### Botões na lista de jogos

| Botão | Faz |
|---|---|
| A / B | abrir / voltar |
| Y | marcar ou desmarcar favorito |
| X | pôr em uma coleção ou tirar dela |
| Start | buscar |
| Select | jogos recentes |
| Esquerda / direita | virar a página; segurando, pular de letra em letra |

### Opções

Em **MiSTer Hi**, no menu principal: idioma, mostrar o endereço IP, começar no menu ou na última lista, e baixar capas.

As coleções são arquivos de texto em `frontend/collections`, com um jogo por linha. O tempo de jogo fica em `frontend/playtime.txt`.

### Desinstalar

Em **Scripts**, escolha **mister_hi_uninstall**. O menu oficial volta, e seus favoritos, coleções, tempo de jogo, capas, screenshots e saves ficam no cartão. Se o menu não abrir, apague no computador a linha `main=frontend/MiSTer_Frontend` do arquivo `MiSTer.ini`.

### Limites desta versão

- Feito para TV por HDMI. Monitores CRT ainda não têm suporte.
- Só o `MiSTer.ini` é configurado. Quem usa outros arquivos `MiSTer_*.ini` precisa repetir neles a linha `main=`.
- O filtro só encontra jogos com informações. Os menus dos cores e as configurações do sistema continuam em inglês.
- As informações dos jogos cobrem arcade, SNES, Mega Drive, NES, N64, PlayStation, Master System, Game Gear, PC Engine, Game Boy, Game Boy Advance, Atari, Neo Geo (só ano e produtora) e outros. Saturn, Mega-CD, 3DO e a maioria dos jogos em CD do PC Engine ainda não têm.

Achou um problema? Abra uma [issue](https://github.com/thiagonunesdev/Main_MiSTer_Hi/issues) com o modelo do controle, o core e o que você fez.

---

## English

A new menu for the MiSTer FPGA with artwork and game information. It opens at power on and during games, and keeps the look of the original menu. The official MiSTer program is not modified.

**Features:**

- Continue the last game, random game, and search across every console and arcade.
- Filter by console, genre, year and number of players.
- Favorites, your own collections, and the games you have played most, with the time spent on each.
- Artwork with year, publisher, genre and players. Missing covers can be downloaded for you if you switch that on.
- Screenshots from the menu of the game, and a gallery to see them on the TV.
- In English or Portuguese.

### Install

The MiSTer must be online.

1. Download [mister_hi_install.sh](https://raw.githubusercontent.com/thiagonunesdev/Main_MiSTer_Hi/db/mister_hi_install.sh) (right click, save link as).
2. Copy it to the `Scripts` folder of the card.
3. On the MiSTer, open **Scripts** and choose **mister_hi_install**.
4. Turn the MiSTer off and on.

Later versions arrive with the Downloader and update_all.

### Artwork

Artwork is not included. To download what is missing, open **MiSTer Hi** in the main menu and switch on **Download covers**. It is off at first. When on, it:

- gets covers from the [libretro-thumbnails](https://github.com/libretro-thumbnails) project, the one RetroArch uses, straight from GitHub;
- never replaces a cover of yours;
- only works in the main menu, and stops when a game or a script starts;
- takes about 0.4 MB for each cover, and stops when the card has less than 1 GB free.

To use your own, put them in:

- `covers/<console>/<game name>.png`, such as `covers/SNES/Chrono Trigger (USA).png`. The console is the name of its folder in `games`.
- `covers/Mame/<short name>.png` for arcade, such as `covers/Mame/ffight.png`.

`.jpg` works too. Games without artwork show a photo of the console.

### Buttons in the list of games

| Button | Action |
|---|---|
| A / B | open / back |
| Y | add or remove a favorite |
| X | put in a collection or take out |
| Start | search |
| Select | recent games |
| Left / right | turn the page; hold to jump by letter |

### Options

In **MiSTer Hi**, in the main menu: language, show the IP address, start in the main menu or in the last list, and download covers.

Collections are text files in `frontend/collections`, one game per line. Play time is kept in `frontend/playtime.txt`.

### Uninstall

In **Scripts**, choose **mister_hi_uninstall**. The official menu comes back; favorites, collections, play time, artwork, screenshots and saves stay on the card. If the menu does not open, delete the line `main=frontend/MiSTer_Frontend` from `MiSTer.ini` on a computer.

### Limits of this version

- Made for TVs over HDMI. CRTs are not supported yet.
- Only `MiSTer.ini` is set up. If you use other `MiSTer_*.ini` files, add the same `main=` line to them.
- The filter only finds games with information. The menus of the cores and the system settings stay in English.
- Game information covers arcade, SNES, Mega Drive, NES, N64, PlayStation, Master System, Game Gear, PC Engine, Game Boy, Game Boy Advance, Atari, Neo Geo (year and maker only) and others. Saturn, Mega-CD, 3DO and most PC Engine CD games have none yet.

Found a problem? Open an [issue](https://github.com/thiagonunesdev/Main_MiSTer_Hi/issues) with your controller, the core and what you did.

---

## Credits and licenses

- Based on [Main_MiSTer](https://github.com/MiSTer-devel/Main_MiSTer), GPL-3.0. Source code: branch [`frontend`](https://github.com/thiagonunesdev/Main_MiSTer_Hi/tree/frontend).
- Game information: [libretro database](https://github.com/libretro/libretro-database), CC BY-SA 4.0, converted to another format.
- Downloaded covers: [libretro-thumbnails](https://github.com/libretro-thumbnails). They belong to the publishers of the games and are not part of this package.
- Console photos: Evan-Amos, Wikimedia Commons, public domain or CC BY-SA 3.0. See [LICENSE.txt](files/frontend/systems/LICENSE.txt).
- List of consoles: [mrext](https://github.com/wizzomafizzo/mrext), GPL-3.0.

MiSTer Hi is a community project, not an official MiSTer one.
