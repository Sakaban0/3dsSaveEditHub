# SaveEditHub

![SaveEditHub](assets/banner.png)

Nintendo 3DS向けのセーブ編集モジュールを起動するハブです。Build-CIA.bat はciaを生成します。


## クレジット

QR認識には [quirc v1.2](https://github.com/dlbeer/quirc/tree/v1.2) を使用しています。[ライセンス](source/quirc/LICENSE)を同梱しています。テスト画像生成用の [QR Code generator](https://github.com/nayuki/QR-Code-generator) の許諾文は tools/qrcodegen.py にあります。

HTTPS 通信には [BearSSL 0.6](https://bearssl.org/) を使用しています。[許諾文](vendor/BearSSL-LICENSE.txt) とソースを vendor に同梱しています。ルート証明書は [curl の Mozilla CA バンドル](https://curl.se/docs/caextract.html)（MPL 2.0）です。初回ビルド時に tools/build_tls.py が通信ライブラリを生成します。

通信ログは SD の 3ds/SaveEditHub/log/ に日付ごとの NET01.log として保存します。JSON と ZIP の取得段階、接続先ホスト、応答コード、通信エラー、ZIP 照合結果を記録します。URL のパスやクエリは記録しません。
