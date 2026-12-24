# shots_sheet.py NAME NAME ...: puts pictures from Saved/Shots on one sheet (Saved/Shots/z.png)
import sys
from PIL import Image
k=sys.argv[1:]; o=Image.new('RGB',(1800,507*((len(k)+1)//2)))
for i,c in enumerate(k): o.paste(Image.open('Saved/Shots/%s.png'%c).convert('RGB').resize((900,506)),(i%2*900,i//2*507))
o.save('Saved/Shots/z.png')
