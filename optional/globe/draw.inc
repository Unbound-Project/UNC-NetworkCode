    static unsigned char previous[648];
    static unsigned char pixels[1024*1024*4];
    LUIElement *element=hks_gettop(L)>0 ? LUI_ToElement(L,1) : nullptr;
    if (element) {
        Material *base=Material_Register_FastFile((char *)"unc_population_globe",7,true,-1);
        if (base && base->info.name && I_strcmp(base->info.name,(char *)"unc_population_globe")==0) {
            bool changed=!s_uncPopulationImage.texture.basemap;
            for (int i=0;i<648;++i) if (previous[i]!=cells[i]) changed=true;
            if (changed) {
                LUI_RasterizeUNCHeatmap(cells,pixels);
                UNC_UploadHeatmapImage(&s_uncPopulationImage,pixels);
                if (s_uncPopulationImage.texture.basemap) memcpy(previous,cells,648);
            }
            if (s_uncPopulationImage.texture.basemap) {
                rgp.heatMapImage=&s_uncPopulationImage;
                element->material=base;ready=true;
            }
        }
    }
