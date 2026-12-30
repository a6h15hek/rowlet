#!/bin/bash
# Runs Rowlet's real program on a computer (Linux), with a pretend Google, a pretend remote control and, if the scene needs it, the Mac's helper with a pretend Claude.
#   ./run.sh                 shows the scenes
#   ./run.sh 8-memory        plays one. Rowlet's notes: out/notes.txt, what the model was told: out/told.txt, the Mac's notes: out/mac/session.log
# Needs: g++, OpenSSL (libssl-dev), Python 3 with numpy, Node.js
cd "$(dirname "$0")" || exit 1; [ -n "$1" ] || { ls scenes/*.txt | sed 's#.*/##; s#\.txt##'; exit; }; [ -f "scenes/$1.txt" ] || { echo "there is no scene $1"; exit 1; }
rm -rf out; mkdir -p out/mac; [ -f sounds/voice.pcm ] || python3 sounds.py; [ -f cert.pem ] || openssl req -x509 -newkey rsa:2048 -nodes -keyout key.pem -out cert.pem -days 3650 -subj /CN=localhost 2>/dev/null
P=../../firmware/components/rowlet; if [ ! -x rowlet_host ] || [ -n "$(find $P host.cpp httpd.cpp stub -newer rowlet_host | head -1)" ]; then echo "building"; gcc -O1 -g -w -c -o echo.o $P/echo_speex.c && g++ -std=gnu++20 -O1 -g -fsanitize=address,undefined,float-cast-overflow -fno-omit-frame-pointer -w -Istub -o rowlet_host host.cpp $P/body.cpp $P/brain.cpp $P/mac.cpp $P/phone.cpp httpd.cpp echo.o -lssl -lcrypto -lpthread || exit 1; fi
python3 fake.py "scenes/$1.json" > out/google.txt 2>&1 & G=$!; sleep 1; timeout 200 ./rowlet_host < "scenes/$1.txt" > out/notes.txt 2>&1 & R=$!; sleep 2
case "$1" in 6-*|7-*|8-*|9-*|1[0-9]-*) curl -s --data-binary @buttons.txt http://127.0.0.1:8080/codes > /dev/null; echo yes > out/mac/youtube.txt; [[ $1 == 9-* || $1 == 1[1-3]-* ]] && printf 'plays\nA song\n' > out/mac/plays.txt
  (l=0; while kill -0 $R 2>/dev/null; do c=$(grep -ac "infrared: THEATRE power" out/notes.txt); [ "$c" != $l ] && { l=$c; if [ $((c % 2)) = 1 ]; then touch out/mac/on; else rm -f out/mac/on out/mac/connected; fi; }; sleep .1; done) &      # every press of "power" switches the pretend home theatre on or off
  python3 ../../mac-app/test/app.py out/mac yes wait180 > out/app.txt 2>&1 & A=$!;; esac
wait $R; kill $G $A 2>/dev/null; grep -v " < " out/notes.txt | grep -a "heard\|action\|named\|the Mac\|!!!!!\|ERROR\|runtime error" | cut -c1-200
