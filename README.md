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

1. Baixe [mister_hi_install_update.sh](https://raw.githubusercontent.com/thiagonunesdev/Main_MiSTer_Hi/db/mister_hi_install_update.sh) (botão direito, salvar link como).
2. Copie o arquivo para a pasta `Scripts` do cartão.
3. No MiSTer, abra **Scripts** e escolha **mister_hi_install_update**.
4. Desligue e ligue o MiSTer.

### Atualizar

As próximas versões chegam pelo Downloader e pelo update_all, junto com o resto. Para atualizar só o MiSTer Hi, abra **Scripts** e escolha **mister_hi_install_update** de novo: ele baixa apenas o que mudou. Nos dois casos, desligue e ligue o MiSTer depois.

### Desempenho

Com o menu fechado, o que o MiSTer Hi acrescenta não usa o processador. Veja as [medições](https://github.com/thiagonunesdev/Main_MiSTer_Hi/blob/frontend/frontend/BENCHMARK.md#português).

### Capas

As capas não vêm no pacote. Para baixar as que faltam, abra **Configurações** no menu principal e, em **Baixar imagens**, escolha **Capa** ou **Tela do jogo**. A opção vem desligada. Ligada, ela:

- baixa só a imagem do jogo em que o cursor parou, nunca a coleção inteira;
- busca no projeto [libretro-thumbnails](https://github.com/libretro-thumbnails), o mesmo do RetroArch, direto do GitHub;
- nunca troca uma capa sua;
- só trabalha com o menu principal ou a lista de jogos na tela, e para assim que você volta ao jogo ou abre um script;
- usa cerca de 0,4 MB por capa ou 0,03 MB por tela, e para quando o cartão tem menos de 1 GB livre.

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
| L / R | trocar de aba no menu principal: Sistemas, Biblioteca, MiSTer |
| Menu | no menu principal, esconder o menu para ver o papel de parede |

Durante o jogo, **Main menu** (no menu do core) volta ao menu principal. Aperte OK duas vezes.

No **Filtrar**, X limpa tudo e Y limpa só a linha do cursor. Nas **Capturas de tela**, X apaga a imagem, depois de confirmar.

### Jogos em HD, SSD ou rede

Funcionam como no menu oficial: discos USB (`games/<console>` no disco), rede em `/media/network` e pastas em `cifs`. Jogos de lugares diferentes aparecem juntos na busca, nos filtros e nas listas. As capas ficam sempre em `covers`, no cartão.

### Opções

Em **Configurações**, no menu principal: volume geral e do core, idioma, começar no menu ou na última lista, baixar imagens, mostrar o endereço IP, mostrar ícones, opacidade e largura do menu, botões dos controles, teclado e mouse, espaço do cartão, arquivo `MiSTer.ini`, jogos no cartão ou USB, informações, e reiniciar. Esquerda e direita mudam o valor.

**Manuais e PDF** abre os arquivos PDF, TXT e MD da pasta `docs` do cartão. No PDF, L e R trocam de página, Start aproxima e Select afasta.

Se você escolher outro arquivo `.ini` que não tenha a linha `main=frontend/MiSTer_Frontend`, abre o menu oficial até o MiSTer ser desligado.

As coleções são arquivos de texto em `frontend/collections`, com um jogo por linha. O tempo de jogo fica em `frontend/playtime.txt`.

### Desinstalar

Em **Scripts**, escolha **mister_hi_uninstall**. Ele pergunta se você quer apagar também as imagens baixadas, e depois as coleções e os tempos de jogo. Favoritos, screenshots, saves e as capas que você colocou nunca são apagados. O menu oficial volta. Se o menu não abrir, apague no computador a linha `main=frontend/MiSTer_Frontend` do arquivo `MiSTer.ini`.

### Limites desta versão

- Feito para TV por HDMI. Monitores CRT ainda não têm suporte.
- Só o `MiSTer.ini` é configurado. Quem usa outros arquivos `MiSTer_*.ini` precisa repetir neles a linha `main=`.
- O filtro só encontra jogos com informações. Os menus dos cores e as configurações do sistema continuam em inglês.
- As informações dos jogos cobrem arcade, SNES, Mega Drive, NES, N64, PlayStation, Master System, Game Gear, PC Engine, Game Boy, Game Boy Advance, Atari, Neo Geo e outros. Saturn, Mega-CD, 3DO e a maioria dos jogos em CD do PC Engine ainda não têm.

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

1. Download [mister_hi_install_update.sh](https://raw.githubusercontent.com/thiagonunesdev/Main_MiSTer_Hi/db/mister_hi_install_update.sh) (right click, save link as).
2. Copy it to the `Scripts` folder of the card.
3. On the MiSTer, open **Scripts** and choose **mister_hi_install_update**.
4. Turn the MiSTer off and on.

### Update

Later versions arrive with the Downloader and update_all. To update only MiSTer Hi, open **Scripts** and choose **mister_hi_install_update** again: it downloads only what has changed. Either way, turn the MiSTer off and on afterwards.

### Performance

With the menu closed, what MiSTer Hi adds does not use the processor. See the [measurements](https://github.com/thiagonunesdev/Main_MiSTer_Hi/blob/frontend/frontend/BENCHMARK.md#english).

### Artwork

Artwork is not included. To download what is missing, open **Settings** in the main menu and set **Download pictures** to **Cover** or **Game screen**. It is off at first. When on, it:

- only downloads the picture of the game the cursor rests on, never the whole collection;
- gets it from the [libretro-thumbnails](https://github.com/libretro-thumbnails) project, the one RetroArch uses, straight from GitHub;
- never replaces a cover of yours;
- only works while the main menu or the list of games is on screen, and stops as soon as you go back to the game or start a script;
- takes about 0.4 MB for each cover and 0.03 MB for each screen, and stops when the card has less than 1 GB free.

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
| L / R | change the tab of the main menu: Systems, Library, MiSTer |
| Menu | in the main menu, hide it to see the wallpaper |

During a game, **Main menu** (in the menu of the core) goes back to the main menu. Press OK twice.

In **Filter**, X clears everything and Y only the row of the cursor. In **Screenshots**, X deletes the picture, after asking.

### Games on a hard disk, SSD or the network

They work as in the official menu: USB disks (`games/<console>` on the disk), the network in `/media/network`, and folders in `cifs`. Games from different places appear together in the search, the filter and the lists. Artwork always goes in `covers` on the card.

### Options

In **Settings**, in the main menu: global and core volume, language, start in the main menu or in the last list, download pictures, show the IP address, show icons, opacity and width of the menu, buttons of the controllers, keyboard and mouse, space on the card, `MiSTer.ini` file, games on the card or USB, information, and restart. Left and right change the value.

**Manuals and PDF** opens the PDF, TXT and MD files of the `docs` folder of the card. In a PDF, L and R turn the page, Start zooms in and Select zooms out.

If you choose another `.ini` file without the line `main=frontend/MiSTer_Frontend`, the official menu opens until the MiSTer is turned off.

Collections are text files in `frontend/collections`, one game per line. Play time is kept in `frontend/playtime.txt`.

### Uninstall

In **Scripts**, choose **mister_hi_uninstall**. It asks whether to delete the downloaded pictures too, and then your collections and play times. Favorites, screenshots, saves and artwork of your own are never deleted. The official menu comes back. If the menu does not open, delete the line `main=frontend/MiSTer_Frontend` from `MiSTer.ini` on a computer.

### Limits of this version

- Made for TVs over HDMI. CRTs are not supported yet.
- Only `MiSTer.ini` is set up. If you use other `MiSTer_*.ini` files, add the same `main=` line to them.
- The filter only finds games with information. The menus of the cores and the system settings stay in English.
- Game information covers arcade, SNES, Mega Drive, NES, N64, PlayStation, Master System, Game Gear, PC Engine, Game Boy, Game Boy Advance, Atari, Neo Geo and others. Saturn, Mega-CD, 3DO and most PC Engine CD games have none yet.

Found a problem? Open an [issue](https://github.com/thiagonunesdev/Main_MiSTer_Hi/issues) with your controller, the core and what you did.

---

## Credits and licenses

- Based on [Main_MiSTer](https://github.com/MiSTer-devel/Main_MiSTer), GPL-3.0. Source code: branch [`frontend`](https://github.com/thiagonunesdev/Main_MiSTer_Hi/tree/frontend).
- Game information: [libretro database](https://github.com/libretro/libretro-database), CC BY-SA 4.0, converted to another format. What it lacks: [Wikidata](https://www.wikidata.org), CC0. Genre and players of Neo Geo games: driver list of [FBNeo](https://github.com/finalburnneo/FBNeo).
- Downloaded pictures: [libretro-thumbnails](https://github.com/libretro-thumbnails). They belong to the publishers of the games and are not part of this package.
- Console photos: Evan-Amos, Wikimedia Commons, public domain or CC BY-SA 3.0. See [LICENSE.txt](files/frontend/systems/LICENSE.txt).
- List of consoles: [mrext](https://github.com/wizzomafizzo/mrext), GPL-3.0.

MiSTer Hi is a community project, not an official MiSTer one.
