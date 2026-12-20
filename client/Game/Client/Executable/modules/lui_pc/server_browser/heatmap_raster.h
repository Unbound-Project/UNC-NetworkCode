// Shared, bounded globe rasterizer: no downloaded images, shaders or allocation.
// Two hemispheres expose the entire population without per-frame texture uploads.
#include "heatmap_land.inc"
static void UNC_HeatmapRaster(const unsigned char *grid, unsigned char *rgba)
{
    const float pi = 3.14159265358979323846f;
    for (int y=0; y<128; ++y) for (int x=0; x<256; ++x) {
        unsigned char *p=rgba+4*(y*256+x);
        float nx=((float)(x%128)-63.5f)/62.0f, ny=(63.5f-(float)y)/62.0f;
        float r=nx*nx+ny*ny;
        p[0]=p[1]=p[2]=p[3]=0;
        if (r>=1.0f) continue;
        float z=sqrtf(1.0f-r);
        float lat=atan2f(ny,sqrtf(1.0f-ny*ny))*180.0f/pi;
        float lon=atan2f(nx,z)*180.0f/pi+(x<128 ? -90.0f : 90.0f);
        if (lon>=180.0f) lon-=360.0f;
        int mx=(int)(lon+180.0f), my=(int)(90.0f-lat);
        if (mx<0) mx=0; if (mx>359) mx=359;
        if (my<0) my=0; if (my>179) my=179;
        int land=(unc_land[my*45+mx/8]>>(7-mx%8))&1;
        float gx=(lon+180.0f)/10.0f-0.5f, gy=(lat+90.0f)/10.0f-0.5f;
        int cx=(int)floorf(gx), cy=(int)floorf(gy);
        float heat=0.0f;
        for (int dy=-1;dy<=1;++dy) for (int dx=-1;dx<=1;++dx) {
            int yy=cy+dy, xx=(cx+dx+36)%36;
            if (yy<0 || yy>=18) continue;
            float a=gx-(float)(cx+dx), b=gy-(float)yy;
            float weight=1.0f-(a*a+b*b)/2.25f;
            if (weight>0.0f) heat+=(float)grid[yy*36+xx]*weight/100.0f;
        }
        if (heat>1.0f) heat=1.0f;
        float light=0.45f+0.55f*z;
        float line=((lon+360.0f)-floorf((lon+360.0f)/30.0f)*30.0f<0.8f ||
                    (lat+90.0f)-floorf((lat+90.0f)/30.0f)*30.0f<0.8f) ? 9.0f : 0.0f;
        float red=((land?47.0f:9.0f)+line)*light;
        float green=((land?66.0f:21.0f)+line)*light;
        float blue=((land?73.0f:30.0f)+line)*light;
        p[0]=(unsigned char)(red*(1.0f-heat)+255.0f*heat);
        p[1]=(unsigned char)(green*(1.0f-heat)+145.0f*heat);
        p[2]=(unsigned char)(blue*(1.0f-heat)+25.0f*heat);
        p[3]=(unsigned char)(r>0.98f ? (1.0f-r)*12750.0f : 255.0f);
    }
}
