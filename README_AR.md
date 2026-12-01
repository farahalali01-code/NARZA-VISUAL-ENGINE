# NARZA VISUAL ENGINE — الإصدار 0.2.1 (مرحلة Alpha، غير مُختبَر داخل اللعبة)

محرك معالجة بصرية (Post-Processing) لـ GTA V Enhanced، مكتوب بهندسة مستقلة (Clean-room) ولا يحتوي أي شيفرة أو ملفات من AuraV أو NVIDIA.

## ما الذي يعمله فعلاً في هذه النسخة
تمريرة D3D12 تُنفَّذ قبل عرض كل إطار: Exposure، توازن اللون (حرارة/تنت)، Contrast، منحنى Filmic أو S-Curve، Saturation، Vignette، Sharpen، Bloom (سلسلة مصغّرة + Gaussian)، مع واجهة ImGui داخل اللعبة، و6 Presets قابلة للتعديل والحفظ، ومقاييس أداء (FPS، 1% Low، زمن GPU الخاص بـ NARZA).

## ما الذي لم يُنفَّذ (ولذلك لا يظهر في الواجهة)
الإضاءة، السماء، السحب، الطقس، الضباب، الانعكاسات، Ambient Occlusion، التحكم بالوقت، Path Tracing. هذه تحتاج بيانات داخل اللعبة (Depth/GBuffer/ذاكرة اللعبة) لم يتم تحليلها بعد. انظر docs/FEATURE_STATUS.md.

## الحصول على الملفات الجاهزة (بدون أوامر أو برامج)
لم أستطع بناء الملف التنفيذي في بيئتي (لا يوجد مترجم Windows). المشروع مجهّز ليُبنى تلقائياً:
1. أنشئ مستودعاً جديداً على GitHub، ثم اسحب محتويات هذا المجلد إلى صفحة "Upload files" (رفع بالسحب والإفلات من المتصفح).
2. افتح تبويب **Actions** ← سيعمل workflow باسم `build` تلقائياً.
3. بعد النجاح (≈5 دقائق) نزّل الملف `NARZA_VISUAL_ENGINE_0.2.1_x64.zip` من قسم Artifacts.
إذا فشل البناء، أرسل لي نص الخطأ من سجل Actions وسأصلحه — الشيفرة لم تُترجم بعد، ويُتوقع احتمال وجود أخطاء ترجمة في أول تشغيل.

## التثبيت
1. فك الضغط.
2. انسخ `NARZA.asi` والمجلد `NARZA` إلى `C:\GAMES\GTAVEnhanced` (أو شغّل `scripts\install.bat "C:\GAMES\GTAVEnhanced"`).
3. شغّل اللعبة **في وضع القصة/Offline فقط**. لا تستخدمه في GTA Online (مخاطر الحظر).
4. اضغط **Insert** لفتح الواجهة.

NARZA.asi لا يحمّل نفسه: يعتمد على أي ASI Loader يعمل لديك أصلاً (الذي يحمّل OpenRPF.asi). لا يستبدل أي ملف من ملفات اللعبة ولا يضيف Proxy DLL.

## الإزالة
احذف `NARZA.asi` والمجلد `NARZA` (أو شغّل `scripts\uninstall.bat`).

## الملفات
- `NARZA\NARZA.ini` الإعدادات العامة، `NARZA\presets\*.ini` الـ Presets، `NARZA\shaders\postfx.hlsl` الشيدر (يُترجم وقت التشغيل)، `NARZA\logs\NARZA.log` السجل.

## الاختبار الذي تستطيع إجراءه (ويحتاجه المشروع)
بعد التشغيل أرسل لي `NARZA\logs\NARZA.log`. أول ما نتحقق منه: سطر "First Present" (صيغة الـ Backbuffer)، وهل ظهرت الواجهة، وهل تغيّرت الصورة. لقياس الأداء فعّل "Write performance CSV" في Performance وأرسل ملف CSV.
