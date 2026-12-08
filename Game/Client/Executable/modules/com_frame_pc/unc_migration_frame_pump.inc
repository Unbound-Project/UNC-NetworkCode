#if BO2_NOT_RETAIL && defined(_WIN32) && !defined(T6_NX)
    if (CL_Frame_DedicatedDvarValue() == 0) {
        static bool registeredMigrationTransport = false;
        if (!registeredMigrationTransport) {
            extern void G_RegisterMigrationTransport(bool (*)(), bool (*)(const void *, unsigned),
                                                     bool (*)(bool), bool (*)(), bool (*)(SaveHeader &));
            G_RegisterMigrationTransport(UNC_DirectMigrationCaptureDue, UNC_DirectMigrationPublish,
                                         UNC_DirectMigrationHandoff, UNC_DirectMigrationManualTransfer,
                                         CL_AttachMigrationListing);
            extern void NetDirectMod_Hmac16(const unsigned char *, const void *, unsigned, unsigned char *);
            UNC_DirectMigrationRegisterAdmission(NetDirectMod_Hmac16, UNC_DirectMigrationPlanAck);
            registeredMigrationTransport = true;
        }
        // The LAN donor publishes its roster on the reliable game queue.
        // Finish the previous server frame before using that queue here.
        if (UNC_DirectMigrationLanTestEnabled() && Dvar_GetBool(com_sv_running)) {
            SV_WaitServer();
            UNC_DirectMigrationNotifyFollowersOfListing();
        }
        UNC_DirectMigrationFrame();
        CL_ReportMigrationQAProgress();
        CL_UpdateDirectMigrationScreen();
        CL_ApplyDirectMigration();
    }
#endif
