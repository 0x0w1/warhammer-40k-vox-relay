plugins { alias(libs.plugins.android.application) }

android {
    namespace = "com.astartes.voxcam"
    compileSdk = 36
    defaultConfig {
        applicationId = "com.astartes.voxcam"
        minSdk = 29
        targetSdk = 36
        versionCode = 1
        versionName = "0.23.0"
    }
    compileOptions {
        sourceCompatibility = JavaVersion.VERSION_17
        targetCompatibility = JavaVersion.VERSION_17
    }
}

dependencies {
    implementation("androidx.activity:activity:1.10.1")
    for (part in listOf("camera2", "lifecycle", "video", "view")) {
        implementation("androidx.camera:camera-$part:1.4.2")
    }
}
