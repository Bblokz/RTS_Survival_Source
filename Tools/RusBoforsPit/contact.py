from PIL import Image
import os
S='D:/UE5Projects/RTS_Survival/Saved/RusBoforsPit/'
W=Image.new('RGB',(3*800,5*450))
for r,d in enumerate(['OLD','A','B','C','D']):
    for c,(v,k) in enumerate((('rts',.52),('low',.55),('crew',.8))):
        p=S+'shots/'+d+'_'+v+'.png'
        if os.path.exists(p):
            m=Image.open(p).convert('RGB'); w,h=m.size
            W.paste(m.crop((int(w*(1-k)/2),int(h*(1-k)/2),int(w*(1+k)/2),int(h*(1+k)/2))).resize((800,450)),(c*800,r*450))
W.save(S+'contact.jpg')
