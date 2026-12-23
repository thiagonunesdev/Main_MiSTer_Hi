#!/bin/bash
# Fetches what Wikidata (CC0) knows about the games of every console, one light query after the other.
# usage: wikidata.sh <output folder> [folder in games...]; make_info.js reads the files, lines: item,field,value
# table: folder in games, items of the console in Wikidata
table='
3DO Q229429
ATARI5200 Q743222
ATARI7800 Q753600
AVision Q379965
Arcadia Q1196518
Astrocade Q805385
Atari2600 Q206261
AtariLynx Q753657
CD-i Q1023103
Casio_PV-1000 Q60407
ChannelF Q1053294
Coleco Q1046862
CreatiVision Q2502670
GAMEBOY Q186437 Q203992
GBA Q188642
GBC Q203992
Gamate Q2395462
GameGear Q751719
GameNWatch Q215034
Intellivision Q1061441
Jaguar Q650601 Q2739670
MegaCD Q1047516
MegaDrive Q10676
MegaDuck Q733136
N64 Q184839
NEOGEO Q1054350 Q64428080
NES Q172742
NeoGeo-CD Q2703883
ODYSSEY2 Q576932
PSX Q10677
PokemonMini Q1759168
S32X Q1063978
SMS Q209868
SNES Q183259
Saturn Q200912
SuperVision Q732683
TGFX16 Q1057377 Q202375
TGFX16-CD Q10854461
VC4000 Q302411
VECTREX Q767631
WonderSwan Q1065792
WonderSwanColor Q1048035
'
out=$1; shift
mkdir -p "$out"
words() { echo "{ ?g $1 ?v FILTER(LANG(?v) IN (\"en\",\"mul\")) BIND(\"$2\" AS ?k) }"; } # names without a language are under "mul"
while read -r folder items; do
	[ -n "$folder" ] || continue
	[ $# = 0 ] || [[ " $* " == *" $folder "* ]] || continue
	of=; for i in $items; do of="$of wd:$i"; done
	query="SELECT DISTINCT ?g ?k ?v WHERE { VALUES ?p { $of } ?g wdt:P400 ?p .
$(words rdfs:label name) UNION $(words skos:altLabel also) UNION $(words wdt:P123/rdfs:label publisher) UNION $(words wdt:P178/rdfs:label developer) UNION $(words wdt:P136/rdfs:label genre)
UNION { ?g wdt:P1873 ?v BIND(\"players\" AS ?k) } UNION { ?g wdt:P577 ?d BIND(YEAR(?d) AS ?v) BIND(\"year\" AS ?k) }
UNION { ?g p:P577 ?s . ?s ps:P577 ?d ; pq:P400 ?p BIND(YEAR(?d) AS ?v) BIND(\"year_here\" AS ?k) }
UNION { ?g p:P123 ?s . ?s pq:P400 ?p ; ps:P123/rdfs:label ?v FILTER(LANG(?v) IN (\"en\",\"mul\")) BIND(\"publisher_here\" AS ?k) } }"
	for try in 1 2 3; do
		if curl -sf -m 90 -A "game-info-script/1.0" -H "Accept: text/csv" --data-urlencode "query=$query" https://query.wikidata.org/sparql > "$out/$folder.tmp" && head -1 "$out/$folder.tmp" | grep -q '^g,k,v'; then
			mv "$out/$folder.tmp" "$out/$folder.csv"; echo "$folder $(grep -c ',name,' "$out/$folder.csv")"; break
		fi
		rm -f "$out/$folder.tmp"; [ $try = 3 ] && echo "$folder FAILED"; sleep $((try * 15))
	done
	sleep 1
done <<< "$table"
