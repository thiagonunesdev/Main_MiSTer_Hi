# MiSTer Hi (beta)

**[Português](#português)** | **[English](#english)**

---

## Português

Um menu novo para o MiSTer FPGA, com capas e informações dos jogos. Abre ao ligar e também durante o jogo, com o visual do menu original. O programa oficial do MiSTer não é alterado.

**O que tem:** continuar o último jogo, busca em todos os consoles e no arcade, favoritos, jogo aleatório, capas com ano, produtora, gênero e jogadores, pulo de letra em letra e screenshot pelo menu do jogo.

### Instalar

O MiSTer precisa estar na internet.

1. Baixe [mister_hi_install.sh](https://raw.githubusercontent.com/thiagonunesdev/Main_MiSTer_Hi/db/mister_hi_install.sh) (botão direito, salvar link como).
2. Copie o arquivo para a pasta `Scripts` do cartão.
3. No MiSTer, abra **Scripts** e escolha **mister_hi_install**.
4. Desligue e ligue o MiSTer.

As próximas versões chegam pelo Downloader e pelo update_all, junto com o resto.

### Capas

As capas não vêm no pacote. Coloque as suas em:

- `covers/<console>/<nome do jogo>.png`, por exemplo `covers/SNES/Chrono Trigger (USA).png`. O nome do console é o da pasta em `games`.
- `covers/Mame/<nome curto>.png` para o arcade, por exemplo `covers/Mame/ffight.png`.

`.jpg` também serve. Sem capa, aparece a foto do console.

### Botões na lista de jogos

| Botão | Faz |
|---|---|
| A / B | abrir / voltar |
| Y | marcar ou desmarcar favorito |
| Start | buscar |
| Select | jogos recentes |
| Esquerda / direita | virar a página; segurando, pular de letra em letra |

### Desinstalar

Em **Scripts**, escolha **mister_hi_uninstall**. O menu oficial volta, e seus favoritos, capas, screenshots e saves ficam no cartão. Se o menu não abrir, apague no computador a linha `main=frontend/MiSTer_Frontend` do arquivo `MiSTer.ini`.

### Limites desta versão

- Feito para TV por HDMI. Monitores CRT ainda não têm suporte.
- Só o `MiSTer.ini` é configurado. Quem usa outros arquivos `MiSTer_*.ini` precisa repetir neles a linha `main=`.
- As informações dos jogos cobrem arcade, SNES, Mega Drive, NES, N64, PlayStation, Master System, Game Gear, PC Engine, Game Boy, Game Boy Advance, Atari, Neo Geo (só ano e produtora) e outros. Saturn, Mega-CD, 3DO e a maioria dos jogos em CD do PC Engine ainda não têm.

Achou um problema? Abra uma [issue](https://github.com/thiagonunesdev/Main_MiSTer_Hi/issues) com o modelo do controle, o core e o que você fez.

---

## English

A new menu for the MiSTer FPGA with artwork and game information. It opens at power on and during games, and keeps the look of the original menu. The official MiSTer program is not modified.

**Features:** continue the last game, search across every console and arcade, favorites, random game, artwork with year, publisher, genre and players, jump by letter, and screenshots from the menu of the game.

### Install

The MiSTer must be online.

1. Download [mister_hi_install.sh](https://raw.githubusercontent.com/thiagonunesdev/Main_MiSTer_Hi/db/mister_hi_install.sh) (right click, save link as).
2. Copy it to the `Scripts` folder of the card.
3. On the MiSTer, open **Scripts** and choose **mister_hi_install**.
4. Turn the MiSTer off and on.

Later versions arrive with the Downloader and update_all.

### Artwork

Artwork is not included. Put yours in:

- `covers/<console>/<game name>.png`, such as `covers/SNES/Chrono Trigger (USA).png`. The console is the name of its folder in `games`.
- `covers/Mame/<short name>.png` for arcade, such as `covers/Mame/ffight.png`.

`.jpg` works too. Games without artwork show a photo of the console.

### Buttons in the list of games

| Button | Action |
|---|---|
| A / B | open / back |
| Y | add or remove a favorite |
| Start | search |
| Select | recent games |
| Left / right | turn the page; hold to jump by letter |

### Uninstall

In **Scripts**, choose **mister_hi_uninstall**. The official menu comes back; favorites, artwork, screenshots and saves stay on the card. If the menu does not open, delete the line `main=frontend/MiSTer_Frontend` from `MiSTer.ini` on a computer.

### Limits of this version

- Made for TVs over HDMI. CRTs are not supported yet.
- Only `MiSTer.ini` is set up. If you use other `MiSTer_*.ini` files, add the same `main=` line to them.
- Game information covers arcade, SNES, Mega Drive, NES, N64, PlayStation, Master System, Game Gear, PC Engine, Game Boy, Game Boy Advance, Atari, Neo Geo (year and maker only) and others. Saturn, Mega-CD, 3DO and most PC Engine CD games have none yet.

Found a problem? Open an [issue](https://github.com/thiagonunesdev/Main_MiSTer_Hi/issues) with your controller, the core and what you did.

---

## Credits and licenses

- Based on [Main_MiSTer](https://github.com/MiSTer-devel/Main_MiSTer), GPL-3.0. Source code: branch [`frontend`](https://github.com/thiagonunesdev/Main_MiSTer_Hi/tree/frontend).
- Game information: [libretro database](https://github.com/libretro/libretro-database), CC BY-SA 4.0, converted to another format.
- Console photos: Evan-Amos, Wikimedia Commons, public domain or CC BY-SA 3.0. See [LICENSE.txt](files/frontend/systems/LICENSE.txt).
- List of consoles: [mrext](https://github.com/wizzomafizzo/mrext), GPL-3.0.

MiSTer Hi is a community project, not an official MiSTer one.
