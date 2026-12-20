PRODUCT_PACKAGES += com.google.android.gmssystem \
    Phonesky \
    PartnerSetupPrebuilt \
    ConfigUpdater \
    Chrome \
    TrichromeLibrary \
    WorkspacePreloadsGmail \
    GoogleServicesFramework \
    PrebuiltGmsCoreVic_AdsDynamite \
    PrebuiltGmsCoreVic_CronetDynamite \
    PrebuiltGmsCoreVic_DynamiteLoader \
    PrebuiltGmsCoreVic_DynamiteModulesA \
    PrebuiltGmsCoreVic_DynamiteModulesC \
    PrebuiltGmsCoreVic_GoogleCertificates \
    PrebuiltGmsCoreVic_MapsDynamite \
    PrebuiltGmsCoreVic_MeasurementDynamite \
    AndroidPlatformServices
PRODUCT_COPY_FILES += vendor/sony/ps4/ruby-services/ps4-ruby-product-permissions.xml:$(TARGET_COPY_OUT_PRODUCT)/etc/permissions/ps4-ruby-product-permissions.xml
PRODUCT_COPY_FILES += vendor/sony/ps4/ruby-services/ps4-ruby-product-sysconfig.xml:$(TARGET_COPY_OUT_PRODUCT)/etc/sysconfig/ps4-ruby-product-sysconfig.xml
PRODUCT_COPY_FILES += vendor/sony/ps4/ruby-services/ps4-ruby-system_ext-permissions.xml:$(TARGET_COPY_OUT_SYSTEM_EXT)/etc/permissions/ps4-ruby-system_ext-permissions.xml
