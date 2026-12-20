// NOT RETAIL: a bounded, locally generated UI heatmap, shared by MP and ZM.
// Called on the UI/main thread only, once per changed snapshot.
extern "C" void UNC_UploadHeatmapImage(GfxImage *image, const unsigned char *pixels)
{
    struct { const void *data; unsigned int pitch; unsigned int slice; } initial = {pixels, 1024*4, 0};
    R_SyncRenderThread();
    if (image->texture.basemap) Image_Release(image);
    image->name = (char *)"$unc_population";
    image->track = 0;
    image->levelCount = 1;
    image->noPicmip = true;
    t6img::Image_Create2DTexture_PC(image, 1024, 1024, 1, 0, (DXGI_FORMAT)28, &initial);
}
