// T6 DARK SURVIVAL -- per-client atmosphere driver

main()
{
    level.surv_atmos_generation = 0;
    level.surv_sky_generation = 0;

    level.surv_sun_orig = getdvarfloat( #"r_lightTweakSunLight" );
    level.surv_sun_color_orig = getdvar( "r_lightTweakSunColor" );
    level.surv_ambient_orig = getdvarfloat( #"r_lightGridIntensity" );
    level.surv_contrast_orig = getdvarfloat( #"r_lightGridContrast" );
    level.surv_sky_temp_orig = getdvarfloat( #"r_skyColorTemp" );
    level.surv_sky_factor0_orig = getdvarfloat( #"r_sky_intensity_factor0" );
    level.surv_sky_factor1_orig = getdvarfloat( #"r_sky_intensity_factor1" );
    level.surv_sky_rotation_orig = getdvarfloat( #"r_skyRotation" );
    level.surv_color_control_orig = getdvar( "cg_useColorControl" );
    level.surv_color_scale_orig = getdvar( "cg_colorScale" );
    level.surv_saturation_orig = getdvarfloat( #"cg_colorSaturation" );
    level.surv_color_temp_orig = getdvarfloat( #"cg_colorTemp" );
    level.surv_sun_color = ( 1, 1, 1 );
    level.surv_color_scale = ( 1, 1, 1 );

    // Never inherit a film-tweak black screen from an interrupted older match.
    setdvar( "r_filmUseTweaks", "0" );
    setdvar( "r_filmTweakEnable", "0" );

    level thread surv_atmosphere_watch();
    level thread surv_custom_music_owner();
}

onprecachegametype()
{
}

surv_custom_music_owner()
{
    // This client script is loaded only by K9. Do not replace the global MP music script
    // or change player music-volume preferences, which would also reduce our custom tracks.
    while ( !getdvarint( "ui_surv_custom_audio" ) )
        wait 0.1;
    while ( !isdefined( level.musicstates ) || !isdefined( level.musicstates["SILENT"] ) )
        wait 0.1;
    wait 0.1;

    // Stock _music.csc owns these handles. Sending SILENT alone cannot interrupt its
    // waittilldone spawn tracks, and its background controller may choose UNDERSCORE again.
    // Clear only that state machine's aliases; playlocalsound custom music is not in it.
    foreach ( state_name in getarraykeys( level.musicstates ) )
    {
        if ( state_name == "SILENT" )
            continue;
        state = level.musicstates[state_name];
        if ( isdefined( state.id ) && state.id != -1 )
            stopsound( state.id );
        if ( isdefined( state.aliasent ) && isdefined( state.loopalias ) && state.loopalias != "" )
            stoploopsound( 0, state.aliasent, 0 );
        state.loopalias = "";
        state.oneshotalias = "";
        state.stinger = "";
        state.waittilldone = 0;
        state.waittillstingerdone = 0;
        state.startdelay = 0;
        state.fadeout = 0;
        state.id = -1;
    }
    level.nextmusicstate = "SILENT";
    level notify( "new_music" );
}

surv_atmosphere_watch()
{
    last_state = -1;
    last_generation = -1;

    for ( ;; )
    {
        state = getdvarint( "ui_surv_atmosphere" );
        server_generation = getdvarint( "ui_surv_atmosphere_gen" );

        if ( state != last_state || server_generation != last_generation )
        {
            last_state = state;
            last_generation = server_generation;
            level.surv_atmos_generation++;
            level.surv_sky_generation++;
            generation = level.surv_atmos_generation;
            level thread surv_atmosphere_blend( generation, state );
        }

        wait 0.1;
    }
}

surv_atmosphere_blend( generation, state )
{
    sun_from = getdvarfloat( #"r_lightTweakSunLight" );
    ambient_from = getdvarfloat( #"r_lightGridIntensity" );
    contrast_from = getdvarfloat( #"r_lightGridContrast" );
    sky_temp_from = getdvarfloat( #"r_skyColorTemp" );
    factor0_from = getdvarfloat( #"r_sky_intensity_factor0" );
    factor1_from = getdvarfloat( #"r_sky_intensity_factor1" );
    saturation_from = getdvarfloat( #"cg_colorSaturation" );
    color_temp_from = getdvarfloat( #"cg_colorTemp" );
    sun_color_from = level.surv_sun_color;
    color_scale_from = level.surv_color_scale;

    sun_to = level.surv_sun_orig;
    ambient_to = level.surv_ambient_orig;
    contrast_to = level.surv_contrast_orig;
    // Intermission is an explicit neutral palette. Do not treat a red value inherited from an
    // interrupted volatile wave as the map default, or every later buy phase restores red.
    sky_temp_to = 6500;
    factor0_to = level.surv_sky_factor0_orig;
    factor1_to = level.surv_sky_factor1_orig;
    saturation_to = 1;
    color_temp_to = 6500;
    sun_color_to = ( 1, 1, 1 );
    color_scale_to = ( 1, 1, 1 );
    use_color = 0;

    if ( state == 1 )
    {
        sun_to = level.surv_sun_orig * 0.22;
        ambient_to = 0.28;
        contrast_to = 1.25;
        factor0_to = 0.42;
        factor1_to = 0.42;
    }
    else if ( state == 2 )
    {
        sun_to = level.surv_sun_orig * 0.10;
        ambient_to = 0.16;
        contrast_to = 1.30;
        // Match normal/storm darkness with a restrained warm/red palette.
        sky_temp_to = 4000;
        factor0_to = 0.12;
        factor1_to = 0.12;
        saturation_to = 0.90;
        color_temp_to = 4000;
        sun_color_to = ( 0.75, 0.42, 0.34 );
        color_scale_to = ( 0.70, 0.52, 0.46 );
        use_color = 1;
    }
    else if ( state == 3 )
    {
        sun_to = level.surv_sun_orig * 0.10;
        ambient_to = 0.16;
        contrast_to = 1.30;
        sky_temp_to = 4500;
        factor0_to = 0.12;
        factor1_to = 0.12;
        saturation_to = 0.88;
        color_temp_to = 4500;
        sun_color_to = ( 0.06, 0.22, 1 );
        color_scale_to = ( 0.34, 0.52, 1 );
        use_color = 1;
    }

    setdvar( "r_filmUseTweaks", "0" );
    setdvar( "r_lightGridEnableTweaks", "1" );

    if ( use_color )
        setdvar( "cg_useColorControl", "1" );

    for ( i = 1; i <= 50; i++ )
    {
        if ( level.surv_atmos_generation != generation )
            return;

        f = ( i * 1.0 ) / 50;
        setdvar( "r_lightTweakSunLight", surv_lerp( sun_from, sun_to, f ) );
        setdvar( "r_lightGridIntensity", surv_lerp( ambient_from, ambient_to, f ) );
        setdvar( "r_lightGridContrast", surv_lerp( contrast_from, contrast_to, f ) );
        setdvar( "r_skyColorTemp", surv_lerp( sky_temp_from, sky_temp_to, f ) );
        setdvar( "r_sky_intensity_factor0", surv_lerp( factor0_from, factor0_to, f ) );
        setdvar( "r_sky_intensity_factor1", surv_lerp( factor1_from, factor1_to, f ) );

        if ( use_color || state == 0 )
        {
            level.surv_sun_color = surv_lerp_color( sun_color_from, sun_color_to, f );
            level.surv_color_scale = surv_lerp_color( color_scale_from, color_scale_to, f );
            setdvar( "r_lightTweakSunColor", surv_color_dvar( level.surv_sun_color, 1 ) );
            setdvar( "cg_colorScale", surv_color_dvar( level.surv_color_scale, 0 ) );
            setdvar( "cg_colorSaturation", surv_lerp( saturation_from, saturation_to, f ) );
            setdvar( "cg_colorTemp", surv_lerp( color_temp_from, color_temp_to, f ) );
        }

        wait 0.1;
    }

    if ( level.surv_atmos_generation != generation )
        return;

    if ( state == 0 )
    {
        setdvar( "r_lightGridEnableTweaks", "0" );
        setdvar( "r_lightTweakSunColor", "1 1 1 1" );
        setdvar( "r_skyColorTemp", "6500" );
        setdvar( "cg_useColorControl", "0" );
        setdvar( "cg_colorScale", "1 1 1" );
        setdvar( "cg_colorSaturation", "1" );
        setdvar( "cg_colorTemp", "6500" );
        setdvar( "r_skyRotation", level.surv_sky_rotation_orig );
        return;
    }

    if ( state == 3 )
    {
        level.surv_sky_generation++;
        sky_generation = level.surv_sky_generation;
        level thread surv_rotate_sky( sky_generation );
    }
}

surv_rotate_sky( generation )
{
    angle = getdvarfloat( #"r_skyRotation" );

    while ( level.surv_sky_generation == generation )
    {
        angle += 0.20;

        if ( angle >= 360 )
            angle -= 360;

        setdvar( "r_skyRotation", angle );
        wait 0.1;
    }
}

surv_lerp( from, to, fraction )
{
    return from + ( ( to - from ) * fraction );
}

surv_lerp_color( from, to, fraction )
{
    return ( surv_lerp( from[0], to[0], fraction ),
             surv_lerp( from[1], to[1], fraction ),
             surv_lerp( from[2], to[2], fraction ) );
}

surv_color_dvar( color, alpha )
{
    value = color[0] + " " + color[1] + " " + color[2];

    if ( alpha )
        value += " 1";

    return value;
}
