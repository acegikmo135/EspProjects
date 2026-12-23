// Maven Central is read through Google's public mirror (works behind restricted proxies); the normal repositories stay as fallback.
val central = "https://maven-central.storage-download.googleapis.com/maven2/"
pluginManagement {
    repositories { google(); maven("https://maven-central.storage-download.googleapis.com/maven2/"); gradlePluginPortal(); mavenCentral() }
}
dependencyResolutionManagement {
    repositoriesMode.set(RepositoriesMode.PREFER_SETTINGS)
    repositories { google(); maven(central); mavenCentral() }
}
rootProject.name = "WiFiSense"
include(":app")
