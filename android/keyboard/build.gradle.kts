plugins { id("org.jetbrains.kotlin.jvm") }
kotlin {
    jvmToolchain(21)
    compilerOptions { jvmTarget.set(org.jetbrains.kotlin.gradle.dsl.JvmTarget.JVM_17) }
}
java { targetCompatibility = JavaVersion.VERSION_17; sourceCompatibility = JavaVersion.VERSION_17 }
dependencies { implementation(project(":telexcore")) }
dependencies { testImplementation(kotlin("test")); testImplementation("junit:junit:4.13.2") }
tasks.test {
    useJUnit()
    // Bộ test chậm (SlowTests.kt): VT_SLOW_TESTS=1 bật; là input để đổi giá trị thì chạy lại.
    inputs.property("vtSlowTests", System.getenv("VT_SLOW_TESTS") ?: "")
    inputs.property("vtRegenKeyPrior", System.getenv("VT_REGEN_KEYPRIOR") ?: "")
    // Dòng số đo của test (stdout "WARMUP …") hiện ngay trong log build/CI — các dòng khác vẫn chỉ ở báo cáo test.
    addTestOutputListener { _, e -> if (e.message.startsWith("WARMUP")) logger.lifecycle(e.message.trimEnd()) }
}
