extern "C" void UNC_UploadHeatmapImage(GfxImage *image,const unsigned char *pixels);
static GfxImage s_uncPopulationImage;

// Renderer/UI teardown invalidates the GPU object while retaining the network's CPU snapshot.
extern "C" void LUI_ReleaseUNCHeatmap(void)
{
    if (!s_uncPopulationImage.texture.basemap) return;
    R_SyncRenderThread();
    if (rgp.heatMapImage==&s_uncPopulationImage) rgp.heatMapImage=0;
    Image_Release(&s_uncPopulationImage);
    memset((uchar *)&s_uncPopulationImage,0,sizeof(s_uncPopulationImage));
}

static void LUI_RasterizeUNCHeatmap(const unsigned char *cells,unsigned char *pixels)
{
    memset(pixels, 0, 1024*1024*4);
    const float radius = 2.0f; // angular radius in degrees
    for (int row=0; row<18; ++row) for (int col=0; col<36; ++col) {
        const unsigned char strength = cells[row*36+col];
        if (!strength) continue;
        const float latitude = -85.0f+row*10.0f;
        const float scale = sinf((90.0f-latitude)*0.01745329252f);
        const float cx = (col+0.5f)*1024.0f/36.0f;
        const float cy = (17.5f-row)*1024.0f/18.0f;
        const int rx = (int)(radius*1024.0f/(360.0f*scale))+1;
        const int ry = (int)(radius*1024.0f/180.0f)+1;
        for (int y=(int)cy-ry; y<=(int)cy+ry; ++y) {
            if (y<0 || y>=1024) continue;
            for (int x=(int)cx-rx; x<=(int)cx+rx; ++x) {
                const float dx=(x+0.5f-cx)*360.0f/1024.0f*scale/radius;
                const float dy=(y+0.5f-cy)*180.0f/1024.0f/radius;
                const float distance=dx*dx+dy*dy;
                if (distance>=1.0f) continue;
                // Bright center, smooth glow fading to transparent.
                const float fade=1.0f-distance;
                const unsigned char value=(unsigned char)(strength*fade*fade);
                const int p=(y*1024+((x+1024)%1024))*4;
                if (value>pixels[p])
                    pixels[p]=pixels[p+1]=pixels[p+2]=pixels[p+3]=value;
            }
        }
    }
}
