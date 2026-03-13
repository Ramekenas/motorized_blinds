#!/bin/bash
port=55555
ufw allow $port
./espota.py -i blinds.local -P $port -f motorized_blinds.ino.wt32-eth01.bin -r
ufw deny $port

