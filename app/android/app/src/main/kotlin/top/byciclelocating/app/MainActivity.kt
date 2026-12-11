package top.byciclelocating.app

import android.Manifest
import android.content.Context
import android.content.Intent
import android.content.pm.PackageManager
import android.net.Uri
import android.provider.Settings
import com.amap.api.location.AMapLocationClient
import com.amap.api.maps.MapsInitializer
import io.flutter.embedding.android.FlutterActivity
import io.flutter.embedding.engine.FlutterEngine
import io.flutter.plugin.common.MethodChannel
import io.flutter.plugin.common.StandardMessageCodec
import io.flutter.plugin.platform.PlatformView
import io.flutter.plugin.platform.PlatformViewFactory

class MainActivity : FlutterActivity() {
    private val mapPreferences by lazy { getSharedPreferences("bkl_amap", MODE_PRIVATE) }
    private val hasMapKey by lazy {
        packageManager.getApplicationInfo(packageName, PackageManager.GET_META_DATA)
            .metaData?.getString("com.amap.api.v2.apikey").orEmpty().isNotBlank()
    }
    private var mapChannel: MethodChannel? = null
    private var activeMap: AmapPlatformView? = null
    private var resumed = false
    private var locationResult: MethodChannel.Result? = null

    override fun configureFlutterEngine(flutterEngine: FlutterEngine) {
        super.configureFlutterEngine(flutterEngine)
        val messenger = flutterEngine.dartExecutor.binaryMessenger
        mapChannel = MethodChannel(messenger, "bkl/amap").apply {
            setMethodCallHandler { call, result ->
                when (call.method) {
                    "status" -> result.success(mapStatus())
                    "agree" -> {
                        if (hasMapKey) {
                            mapPreferences.edit().putBoolean("privacy_agreed", true).apply()
                        }
                        result.success(null)
                    }
                    "requestLocation" -> requestMapLocation(result)
                    "openSettings" -> {
                        startActivity(Intent(
                            Settings.ACTION_APPLICATION_DETAILS_SETTINGS,
                            Uri.fromParts("package", packageName, null),
                        ))
                        result.success(null)
                    }
                    else -> result.notImplemented()
                }
            }
        }
        flutterEngine.platformViewsController.registry.registerViewFactory(
            "bkl/amap-view",
            object : PlatformViewFactory(StandardMessageCodec.INSTANCE) {
                override fun create(context: Context, viewId: Int, args: Any?): PlatformView {
                    check(mapStatus() == "ready") { "高德地图尚未启用" }
                    MapsInitializer.updatePrivacyShow(applicationContext, true, true)
                    MapsInitializer.updatePrivacyAgree(applicationContext, true)
                    AMapLocationClient.updatePrivacyShow(applicationContext, true, true)
                    AMapLocationClient.updatePrivacyAgree(applicationContext, true)
                    activeMap?.dispose()
                    return AmapPlatformView(context, viewId, messenger, ::onMapDisposed).also { view ->
                        activeMap = view
                        if (resumed) resumeMap(view)
                    }
                }
            },
        )
    }

    override fun cleanUpFlutterEngine(flutterEngine: FlutterEngine) {
        locationResult?.error("activity_detached", "定位授权已中断", null)
        locationResult = null
        mapChannel?.setMethodCallHandler(null)
        mapChannel = null
        super.cleanUpFlutterEngine(flutterEngine)
    }

    override fun onResume() {
        super.onResume()
        resumed = true
        activeMap?.takeUnless { it.disposed }?.let(::resumeMap)
    }

    override fun onPause() {
        resumed = false
        activeMap?.pause()
        super.onPause()
    }

    override fun onDestroy() {
        activeMap?.dispose()
        activeMap = null
        super.onDestroy()
    }

    override fun onRequestPermissionsResult(
        requestCode: Int,
        permissions: Array<out String>,
        grantResults: IntArray,
    ) {
        super.onRequestPermissionsResult(requestCode, permissions, grantResults)
        if (requestCode == LOCATION_PERMISSION_REQUEST) {
            val result = locationResult
            locationResult = null
            result?.success(null)
        }
    }

    private fun mapStatus(): String = when {
        !hasMapKey -> "unavailable"
        !mapPreferences.getBoolean("privacy_agreed", false) -> "consent"
        !hasLocationPermission() -> "location"
        else -> "ready"
    }

    private fun onMapDisposed(view: AmapPlatformView) {
        if (activeMap === view) activeMap = null
    }

    private fun resumeMap(view: AmapPlatformView) {
        view.resume()
        view.setLocationEnabled(hasLocationPermission())
    }

    private fun requestMapLocation(result: MethodChannel.Result) {
        when {
            mapStatus() == "ready" -> result.success(null)
            mapStatus() != "location" -> result.error("consent_required", "请先同意隐私说明", null)
            locationResult != null -> result.error("request_pending", "定位授权正在处理", null)
            else -> {
                locationResult = result
                requestPermissions(
                    arrayOf(Manifest.permission.ACCESS_COARSE_LOCATION, Manifest.permission.ACCESS_FINE_LOCATION),
                    LOCATION_PERMISSION_REQUEST,
                )
            }
        }
    }

    private fun hasLocationPermission(): Boolean =
        checkSelfPermission(Manifest.permission.ACCESS_COARSE_LOCATION) == PackageManager.PERMISSION_GRANTED ||
            checkSelfPermission(Manifest.permission.ACCESS_FINE_LOCATION) == PackageManager.PERMISSION_GRANTED

    private companion object {
        const val LOCATION_PERMISSION_REQUEST = 4102
    }
}
