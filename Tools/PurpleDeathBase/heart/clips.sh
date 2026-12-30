#!/bin/bash
# After film.sh gpu 1 and 2: both films (silent), the rest beat beside H.mp4, and contact sheets. Output: Saved/PurpleFaction/base/heart/clips
cd D:/UE5Projects/RTS_Survival; O=Saved/PurpleFaction/base/heart; F=Saved/PurpleFaction/units/spines/runs/pd_heart; C=$O/clips; mkdir -p $C
X264="-c:v libx264 -crf 19 -pix_fmt yuv420p"
ffmpeg -y -loglevel error -framerate 30 -i ${F}1_gpu/f%05d.png -framerate 30 -i ${F}2_gpu/f%05d.png -filter_complex "[0:v][1:v]concat=n=2:v=1" $X264 $C/heart_film.mp4
ffmpeg -y -loglevel error -framerate 30 -t 3.7 -i ${F}1_gpu/f%05d.png -ss 0.0667 -t 3.7 -i Saved/PurpleFaction/concepts/buildings/01_heart_beat/clips/H.mp4 -filter_complex "[1:v]fps=30,scale=-2:720[a];[0:v]crop=1160:1080,scale=-2:720[b];[a][b]hstack" $X264 -t 3.7 $C/heart_beside_H.mp4
sheet() { ffmpeg -y -loglevel error -framerate 30 -start_number $3 -i ${F}$1_gpu/f%05d.png -vf "select=not(mod(n\,$4)),crop=1160:1080,scale=480:-1,tile=4x$5" -frames:v 1 $C/sheet_$2.jpg; }
sheet 1 rest 0 5 2; sheet 1 low 120 5 2; sheet 1 eggs 162 7 2; sheet 1 hard 222 6 3; sheet 2 weak 0 14 3; sheet 2 death 177 12 3
ls -la $C
