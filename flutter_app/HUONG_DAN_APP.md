# App Flutter - Cửa thông minh (giai đoạn 1)

Chức năng: đăng nhập EMQX, xem trạng thái cửa, mở/đóng cửa qua Internet hoặc Bluetooth,
cài WiFi cho ESP32 (quét, gửi, reset). Dùng đúng giao thức của firmware hiện tại, KHÔNG cần sửa firmware.

## Cài đặt (chạy trong thư mục flutter_app)

```
flutter create --org com.sivuong --project-name cua_thong_minh --platforms=android,ios .
flutter pub add mqtt_client flutter_blue_plus flutter_secure_storage
```

Lệnh `flutter create .` không ghi đè thư mục `lib/` đã có. Nếu nó tạo lại `lib/main.dart` kiểu mẫu
(bộ đếm), hãy chép lại `main.dart` từ bản trong thư mục này. Xóa file `test/widget_test.dart`
(nó gọi tới app mẫu cũ, chỉ ảnh hưởng `flutter test`).

## Cấp quyền Android

Mở `android/app/src/main/AndroidManifest.xml`, thêm các dòng sau NGAY TRƯỚC thẻ `<application`:

```xml
<uses-permission android:name="android.permission.INTERNET"/>
<uses-feature android:name="android.hardware.bluetooth_le" android:required="false"/>
<uses-permission android:name="android.permission.BLUETOOTH_SCAN" android:usesPermissionFlags="neverForLocation"/>
<uses-permission android:name="android.permission.BLUETOOTH_CONNECT"/>
<uses-permission android:name="android.permission.BLUETOOTH" android:maxSdkVersion="30"/>
<uses-permission android:name="android.permission.BLUETOOTH_ADMIN" android:maxSdkVersion="30"/>
<uses-permission android:name="android.permission.ACCESS_FINE_LOCATION" android:maxSdkVersion="30"/>
<uses-permission android:name="android.permission.ACCESS_COARSE_LOCATION" android:maxSdkVersion="28"/>
```

## Chạy

```
flutter devices
flutter run -d <ma-dien-thoai>
```

Bluetooth chỉ thử được trên điện thoại thật.

## Ghi chú

- Đăng nhập bằng tài khoản EMQX giống trang web. App kết nối TLS cổng 8883 (trang web dùng WebSocket 8084).
  Nếu app báo không kết nối được, kiểm tra cổng 8883 trong EMQX Cloud console.
- `flutter_blue_plus` bản 2.x yêu cầu khai báo giấy phép. Mã đã dùng `License.nonprofit`
  (miễn phí cho dùng cá nhân / học tập). Nếu sau này dùng thương mại cần mua giấy phép và đổi thành `License.commercial`
  trong `lib/ble_service.dart`.
- Mật khẩu EMQX lưu bằng `flutter_secure_storage` (khóa Android Keystore) khi tick "Nhớ đăng nhập".
- Giai đoạn 2: camera + nhận diện khuôn mặt (xem kế hoạch).
