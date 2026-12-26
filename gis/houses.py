"""Approximate roof rectangles traced on the 2025 NAIP crop.

Center pixel, length and width in pixels, clockwise angle, driveway bends
from the street toward the house. Canopy-hidden sections are estimates.
"""
import csv
import numpy as np

lots = [
    (63,273,29,20,74, [(154,295),(114,294),(80,282)]),
    (242,401,30,17,74, [(188,425),(222,422),(248,419)]),
    (132,451,44,18,82, [(188,410),(115,422),(118,444)]),
    (166,568,28,21,69, [(237,574),(169,594)]),
    (338,538,26,16,-5, [(247,600),(277,566),(311,542)]),
    (327,660,24,16,-4, [(262,640),(299,654)]),
    (213,702,28,18,78, [(287,715),(266,722),(227,711)]),
    (345,758,29,18,79, [(291,761),(329,750)]),
    (217,806,36,19,88, [(292,841),(235,836),(222,827)]),
    (347,862,24,17,94, [(291,860),(322,865)]),
    (242,900,30,17,93, [(289,933),(255,932),(241,922)]),
    (351,948,30,17,89, [(290,968),(341,970)]),
    (262,1020,33,24,77, [(293,985),(267,996)]),
    (295,1112,30,19,59, [(354,1106),(314,1131)]),
    (338,1189,28,20,45, [(388,1154),(376,1200),(356,1198)]),
]


def add_lots(folder, terrain, edge):
    with (folder/"houses.csv").open("w",newline="") as file:
        writer = csv.writer(file)
        for x,y,length,width,angle,path in lots:
            # Clip a foundation below the sloped site and use the local median grade.
            row,col = 504+round((y-640)/2),504+round((x-200)/2)
            r = round(length/4)
            site = terrain[row-r:row+r+1,col-r:col+r+1]
            writer.writerow([(x-200)*50,(y-640)*50,round(np.median(site)*100),
                             length*50,width*50,angle,round(site.min()*100)-100])
            points = np.array(path+[(x,y)])+[808,368]
            assert edge[points[0,1],points[0,0]] < 0
            for a,b in zip(points,points[1:]):
                left,top = np.minimum(a,b)-12
                right,bottom = np.maximum(a,b)+13
                j,i = np.mgrid[top:bottom,left:right]-a[::-1,None,None]
                dx,dy = b-a
                t = np.clip((i*dx+j*dy)/(dx*dx+dy*dy),0,1)
                view = edge[top:bottom,left:right]
                np.minimum(view,np.hypot(i-t*dx,j-t*dy)/2-1.65,out=view)
