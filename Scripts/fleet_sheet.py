# fleet_sheet.py TAGS: puts the pictures fleet.sh took on one sheet (Saved/Shots/z.png)
import sys
from PIL import Image
k=sys.argv[1]; o=Image.new('RGB',(1776,500*((len(k)+1)//2)))
for i,c in enumerate(k): o.paste(Image.open('Saved/Shots/fl%s.png'%c).convert('RGB').resize((888,500)),(i%2*888,i//2*500))
o.save('Saved/Shots/z.png')
