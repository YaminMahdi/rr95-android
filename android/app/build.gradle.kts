import groovy.json.JsonSlurper
import java.util.Properties

plugins {
    id("com.android.application")
}

val repository: File = rootDir.parentFile
val tools: File = repository.resolve(".tools")
val sdl3 = tools.resolve("android/sdl3/SDL3-3.4.20.aar")
if (!sdl3.isFile) throw GradleException("SDL3 is missing. Run: python scripts/setup_android.py")

@Suppress("UNCHECKED_CAST")
val hostTools = tools.resolve("paths.json").takeIf(File::isFile)?.let { JsonSlurper().parse(it) as Map<String, String> }.orEmpty()

// A personal release key: storeFile, storePassword, keyAlias and keyPassword in android/keystore.properties.
val releaseKey = rootDir.resolve("keystore.properties").takeIf(File::isFile)
    ?.let { file -> Properties().apply { file.inputStream().use(::load) } }

android {
    namespace = "com.mlab.road.rash"
    compileSdk = 36
    ndkVersion = "28.2.13676358"

    defaultConfig {
        applicationId = "com.mlab.road.rash"
        minSdk = 24
        targetSdk = 36
        versionCode = 3
        versionName = "1.2.0"
        ndk {
            // Every current phone is arm64. x86_64 is for the emulator, ChromeOS and Intel tablets.
            abiFilters += providers.gradleProperty("rr95.abis").orElse("arm64-v8a,x86_64").get().split(',')
        }
        externalNativeBuild {
            cmake {
                targets("rr95")
                arguments("-DANDROID_STL=c++_static", "-DBUILD_TESTING=OFF")
                hostTools["ninja"]?.let { arguments("-DCMAKE_MAKE_PROGRAM=${it.replace('\\', '/')}") }
                providers.gradleProperty("rr95.python").orNull?.let { arguments("-DPython3_EXECUTABLE=${it.replace('\\', '/')}") }
            }
        }
    }

    externalNativeBuild {
        cmake {
            path = repository.resolve("CMakeLists.txt")
        }
    }

    signingConfigs {
        releaseKey?.let { key ->
            create("personal") {
                storeFile = rootDir.resolve(key.getProperty("storeFile"))
                storePassword = key.getProperty("storePassword")
                keyAlias = key.getProperty("keyAlias")
                keyPassword = key.getProperty("keyPassword")
            }
        }
    }

    buildTypes {
        debug {
            // The game runs its races on the CPU, so even test builds keep the optimizer on.
            externalNativeBuild { cmake { arguments("-DCMAKE_BUILD_TYPE=RelWithDebInfo") } }
        }
        release {
            isMinifyEnabled = true
            isShrinkResources = true
            proguardFiles(getDefaultProguardFile("proguard-android-optimize.txt"), "proguard-rules.pro")
            signingConfig = signingConfigs.findByName("personal") ?: signingConfigs.getByName("debug")
            externalNativeBuild { cmake { arguments("-DCMAKE_BUILD_TYPE=Release") } }
        }
    }

    buildFeatures {
        prefab = true
        buildConfig = true
    }

    compileOptions {
        sourceCompatibility = JavaVersion.VERSION_17
        targetCompatibility = JavaVersion.VERSION_17
    }

    androidResources {
        noCompress += "zip"
    }

    lint {
        abortOnError = true
        checkReleaseBuilds = false
    }
}

dependencies {
    implementation(files(sdl3))
    testImplementation("junit:junit:4.13.2")
}

/** The port's own menu art, fonts and General MIDI bank, unpacked by the app on first start. */
abstract class PackPortFiles : Zip() {
    @get:OutputDirectory
    abstract val assets: DirectoryProperty
}

val packPortFiles = tasks.register<PackPortFiles>("packPortFiles") {
    assets.set(layout.buildDirectory.dir("generated/portFiles"))
    destinationDirectory.set(assets)
    archiveFileName.set("rr95data.zip")
    isPreserveFileTimestamps = false
    isReproducibleFileOrder = true
    from(repository.resolve("assets/rr95data")) { into("rr95data") }
    from(repository.resolve("assets/linux/GM.sf2")) { into("rr95data/SOUNDFONTS/default") }
    from(repository.resolve("LICENSE"))
}

/**
 * Game files put in assets/data for a local build, packed so that the app can copy them on first
 * start and skip the file screen. Without the archive the app asks for files.
 */
abstract class PackBundledGame : Zip() {
    @get:OutputDirectory
    abstract val assets: DirectoryProperty
}

val bundledGame = repository.resolve("assets/data")
val gameAvailable = listOf("AUDIO", "DATA", "IMAGES", "TEXT").all { File(bundledGame, it).isDirectory }

val bundlesGame = providers.gradleProperty("rr95.bundleGame").orNull?.toBooleanStrict() ?: gameAvailable
if (bundlesGame && !gameAvailable) {
    throw GradleException("Expected AUDIO, DATA, IMAGES and TEXT under assets/data")
}

val packBundledGame = tasks.register<PackBundledGame>("packBundledGame") {
    assets.set(layout.buildDirectory.dir("generated/gameFiles"))
    destinationDirectory.set(assets)
    archiveFileName.set("roadrash.zip")
    isPreserveFileTimestamps = false
    isReproducibleFileOrder = true
    from(bundledGame) {
        include("AUDIO/**", "DATA/**", "IMAGES/**", "TEXT/**")
    }
}

androidComponents {
    onVariants { variant ->
        variant.sources.assets?.addGeneratedSourceDirectory(packPortFiles, PackPortFiles::assets)
        if (bundlesGame) variant.sources.assets?.addGeneratedSourceDirectory(packBundledGame, PackBundledGame::assets)
        // Road_Rash_v1.2.0-release.apk
        variant.outputs.forEach {
            val output = it as com.android.build.api.variant.impl.VariantOutputImpl
            val projectName = rootProject.name.replace(" ", "_")
            val version = output.versionName.get()
            val buildType = variant.name
            output.outputFileName = "${projectName}_v$version-$buildType.apk"
        }
    }
}
