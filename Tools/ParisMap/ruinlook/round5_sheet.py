from PIL import Image,ImageDraw,ImageFont
f=ImageFont.truetype('arial.ttf',20)
# piece: crop (x,y,w,h) at 18 m, at 30 m; 16:9
C=[('quay',(620,300,800,450),(560,330,800,450)),('broken',(560,240,800,450),(640,330,640,360)),('boat',(380,300,1000,563),(560,330,640,360)),('metro',(640,120,800,450),(660,200,640,360)),
   ('pier',(560,180,800,450),(640,330,800,450)),('roofa',(700,360,800,450),(760,380,480,270)),('roofc',(700,560,640,360),(760,560,480,270)),('drums',(720,400,480,270),(760,440,400,225)),('statueb',(300,400,800,450),(740,480,480,270))]
s=Image.new('RGB',(1920,270*len(C))); d=ImageDraw.Draw(s)
for i,(n,a,b) in enumerate(C):
    for j,(m,c,side) in enumerate(((18,a,'before'),(18,a,'after'),(30,b,'before'),(30,b,'after'))):
        im=Image.open('pics/r5/%s_%s_%d.png'%(side,n,m)).convert('RGB').crop((c[0],c[1],c[0]+c[2],c[1]+c[3])).resize((480,270),Image.LANCZOS)
        s.paste(im,(480*j,270*i)); d.text((480*j+6,270*i+4),'%s  %s  %d m'%(side,n,m),fill='white',font=f,stroke_width=2,stroke_fill='black')
s.save('sheet_round5.jpg',quality=92)
