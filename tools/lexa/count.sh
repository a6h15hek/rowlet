#!/bin/bash
# Plays recorded sentences into the ears of the device, without a sound, and counts how often it notices its name. While it runs, the name only gets written down and nothing else happens.
#   ./count.sh rowlet.local folder        the folder holds .raw files: 16 bit, one channel, 16,000 a second, up to 30 s each
A="http://${1:?address of the device}:8080"; D=${2:?folder with the recordings}; n=0; heard=0; yes=0
curl -s -m 5 "$A/state" | tr ',' '\n' | grep '"ears"' || { echo "no answer from $A"; exit 1; }
for f in "$D"/*.raw; do
  curl -s -m 5 -d "trial 60" "$A/do" > /dev/null; curl -s -m 20 --data-binary @"$f" "$A/hear" > /dev/null; sleep $(( $(wc -c < "$f") / 32000 + 3 ))
  L=$(curl -s -m 8 "$A/log" | awk '/test sound/{x=""} {x=x $0 "\n"} END{printf "%s", x}'); e=$(grep -c 'trial: ear' <<< "$L"); y=$(grep -c 'it would listen now' <<< "$L")
  n=$((n+1)); [ "$e" -gt 0 ] && heard=$((heard+1)); [ "$y" -gt 0 ] && yes=$((yes+1)); printf '%-32s %s\n' "$(basename "$f")" "$([ "$y" -gt 0 ] && echo 'it would listen' || { [ "$e" -gt 0 ] && echo 'heard the name, but the rules say no' || echo -; })"
done
curl -s -m 5 -d "trial 0" "$A/do" > /dev/null; echo "$n sentences: the name was heard in $heard, and in $yes it would have started to listen"
