// SPDX-License-Identifier: GPL-3.0-or-later
package com.astartes.voxcam;

import android.Manifest;
import android.content.ContentValues;
import android.content.pm.PackageManager;
import android.graphics.Color;
import android.media.MediaMetadata;
import android.media.AudioTrack;
import android.media.AudioFormat;
import android.media.AudioAttributes;
import android.media.session.MediaSession;
import android.media.session.PlaybackState;
import android.net.Uri;
import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import android.provider.MediaStore;
import android.view.Gravity;
import android.view.WindowManager;
import android.widget.*;
import androidx.activity.ComponentActivity;
import androidx.camera.core.*;
import androidx.camera.lifecycle.ProcessCameraProvider;
import androidx.camera.video.*;
import androidx.camera.view.PreviewView;
import java.util.concurrent.Executor;

/** The Fit3 has three transport keys. Only advertise them while the preview is visible. */
public final class CameraActivity extends ComponentActivity {
    private final Handler handler = new Handler(Looper.getMainLooper());
    private Executor main;
    private ProcessCameraProvider provider;
    private PreviewView preview;
    private TextView status, detail;
    private Button trigger, audio;
    private ImageView last;
    private Camera camera;
    private ImageCapture still;
    private VideoCapture<Recorder> video;
    private Recording recording;
    private MediaSession session;
    private boolean front, visible, saving, paused, sound, loading, ready;
    private int mode, remaining, generation;
    private float zoom = 1;
    private static final String[] MODES = {"PHOTO","3S","5S","10S","ZOOM","VIDEO"};
    private boolean movie() { return mode == MODES.length-1; }
    private boolean allowed(String permission) {
        return checkSelfPermission(permission)==PackageManager.PERMISSION_GRANTED;
    }
    private TextView line(LinearLayout panel, int size) {
        TextView text = new TextView(this);
        text.setTextSize(size);
        text.setGravity(Gravity.CENTER);
        text.setTextColor(Color.WHITE);
        text.setPadding(8,14,8,14);
        panel.addView(text,-1,-2);
        return text;
    }
    private Button button(LinearLayout row, String text, Runnable action) {
        Button b = new Button(this);
        b.setText(text);
        b.setOnClickListener(v -> action.run());
        row.addView(b,new LinearLayout.LayoutParams(0,-2,1));
        return b;
    }
    @Override public void onCreate(Bundle state) {
        super.onCreate(state);
        main=getMainExecutor();
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        LinearLayout panel=new LinearLayout(this);
        panel.setOrientation(LinearLayout.VERTICAL);
        panel.setBackgroundColor(0xff101c2a);
        panel.setOnApplyWindowInsetsListener((v,insets)->{
            var bars=androidx.core.view.WindowInsetsCompat.toWindowInsetsCompat(insets,v)
                    .getInsets(androidx.core.view.WindowInsetsCompat.Type.systemBars()
                            |androidx.core.view.WindowInsetsCompat.Type.displayCutout());
            v.setPadding(bars.left,bars.top,bars.right,bars.bottom);
            return insets;
        });
        status=line(panel,20);
        preview=new PreviewView(this);
        preview.setScaleType(PreviewView.ScaleType.FIT_CENTER);
        panel.addView(preview,new LinearLayout.LayoutParams(-1,0,1));
        detail=line(panel,14);
        LinearLayout controls=new LinearLayout(this);
        panel.addView(controls,-1,-2);
        button(controls,"모드",this::cycle);
        trigger=button(controls,"촬영",this::shoot);
        button(controls,"전후면",this::flip);
        LinearLayout options=new LinearLayout(this);
        panel.addView(options,-1,-2);
        last=new ImageView(this);
        last.setContentDescription("마지막 촬영 열기");
        int size=(int)(getResources().getDisplayMetrics().density*56);
        options.addView(last,size,size);
        button(options,"줌 −",()->adjust(-0.5f));
        button(options,"줌 +",()->adjust(0.5f));
        audio=button(options,"무음",()->{
            if(recording!=null) return;
            if(!allowed(Manifest.permission.RECORD_AUDIO))
                requestPermissions(new String[]{Manifest.permission.RECORD_AUDIO},2);
            else sound=!sound;
            render();
        });
        setContentView(panel);
        detail.setText("핏3에서 CAMERA 또는 MEDIA를 여세요.\n연결 중 미디어 키가 카메라를 제어합니다.");
        if(!allowed(Manifest.permission.CAMERA))
            requestPermissions(new String[]{Manifest.permission.CAMERA},1);
    }
    @Override public void onRequestPermissionsResult(int code,String[] keys,int[] grants) {
        super.onRequestPermissionsResult(code,keys,grants);
        sound=code==2 && allowed(Manifest.permission.RECORD_AUDIO);
        connect();
    }
    @Override protected void onResume() {
        super.onResume();
        visible=true;
        connect();
    }
    @Override protected void onPause() {
        visible=false;
        ready=false;
        remaining=0;
        handler.removeCallbacks(countdown);
        if(session!=null) {
            session.setActive(false);
            session.release();
            session=null;
        }
        if(recording!=null && !saving) {
            saving=true;
            recording.stop();
        }
        if(provider!=null) provider.unbindAll();
        camera=null;
        generation++;
        super.onPause();
    }
    private void connect() {
        if(!visible || loading) return;
        if(!allowed(Manifest.permission.CAMERA)) {
            status.setText("카메라 권한이 필요합니다");
            trigger.setText("권한 요청");
            return;
        }
        if(provider!=null) { if(camera==null) bind(); return; }
        loading=true;
        var future=ProcessCameraProvider.getInstance(this);
        future.addListener(()->{
            loading=false;
            try { provider=future.get(); bind(); }
            catch(Exception ex) { detail.setText("카메라 연결 실패. 촬영 버튼으로 재시도하세요."); }
        },main);
    }
    private CameraSelector lens() {
        return front ? CameraSelector.DEFAULT_FRONT_CAMERA : CameraSelector.DEFAULT_BACK_CAMERA;
    }
    private void bind() {
        if(!visible || provider==null) return;
        int current=++generation;
        provider.unbindAll();
        camera=null;
        ready=false;
        try {
            if(!provider.hasCamera(lens())) front=!front;
            Preview view=new Preview.Builder().build();
            view.setSurfaceProvider(preview.getSurfaceProvider());
            if(movie()) {
                video=VideoCapture.withOutput(new Recorder.Builder().build());
                camera=provider.bindToLifecycle(this,lens(),view,video);
            } else {
                still=new ImageCapture.Builder().setCaptureMode(ImageCapture.CAPTURE_MODE_MINIMIZE_LATENCY).build();
                camera=provider.bindToLifecycle(this,lens(),view,still);
            }
            camera.getCameraInfo().getCameraState().observe(this,new androidx.lifecycle.Observer<>() {
                @Override public void onChanged(CameraState state) {
                    if(current!=generation) return;
                    if(state.getType()==CameraState.Type.OPEN) {
                        camera.getCameraInfo().getCameraState().removeObserver(this);
                        startRemote();
                        adjust(0);
                    } else if(state.getError()!=null) detail.setText("카메라 사용 불가. 다른 카메라 앱을 닫으세요.");
                }
            });
        } catch(Exception ex) {
            detail.setText("이 렌즈에서 지원하지 않는 모드입니다.");
            if(movie()) { mode=0; bind(); }
        }
        render();
    }
    private void startRemote() {
        boolean first=session==null;
        ready=true;
        if(first) {
            session=new MediaSession(this,"VOX CAM");
            session.setCallback(new MediaSession.Callback(){
                private boolean active() { return visible && ready && session!=null && session.isActive(); }
                @Override public void onSkipToNext() { if(active()) flip(); }
                @Override public void onSkipToPrevious() { if(active()) cycle(); }
                @Override public void onPlay() { if(active()) shoot(); }
                @Override public void onPause() { if(active()) shoot(); }
            },handler);
        }
        render();
        session.setPlaybackState(new PlaybackState.Builder()
                .setActions(PlaybackState.ACTION_SKIP_TO_NEXT|PlaybackState.ACTION_SKIP_TO_PREVIOUS
                        |PlaybackState.ACTION_PLAY|PlaybackState.ACTION_PAUSE|PlaybackState.ACTION_PLAY_PAUSE)
                .setState(PlaybackState.STATE_PLAYING,0,1).build());
        session.setActive(true);
        if(first) readyCue();
    }
    // Android assigns transport buttons to the last audible player.
    // Use a finite, quiet ready chime and release the track immediately after it.
    private void readyCue() {
        try {
            short[] tone=new short[4800];
            for(int i=0;i<tone.length;i++)
                tone[i]=(short)(2200*Math.sin(i*2*Math.PI*660/24000)*Math.sin(i*Math.PI/tone.length));
            AudioTrack cue=new AudioTrack.Builder()
                    .setAudioAttributes(new AudioAttributes.Builder().setUsage(AudioAttributes.USAGE_MEDIA).build())
                    .setAudioFormat(new AudioFormat.Builder().setSampleRate(24000)
                            .setEncoding(AudioFormat.ENCODING_PCM_16BIT)
                            .setChannelMask(AudioFormat.CHANNEL_OUT_MONO).build())
                    .setBufferSizeInBytes(2*tone.length).setTransferMode(AudioTrack.MODE_STATIC).build();
            handler.postDelayed(cue::release,500);
            cue.write(tone,0,tone.length);
            cue.play();
        } catch(IllegalStateException | IllegalArgumentException unavailable) {
            detail.setText("준비음 재생 실패. 미디어 연결을 확인하세요.");
        }
    }
    private void render() {
        String action=!ready?"OPENING":saving?"SAVING":remaining>0?"IN "+remaining:recording!=null?
                (paused?"PAUSED":"REC"):MODES[mode];
        String factor=zoom==(int)zoom ? Integer.toString((int)zoom) : Float.toString(zoom);
        String state=(front?"FRONT ":"REAR ")+action+" "+factor+"X";
        status.setText("VOX CAM   "+state);
        trigger.setText(remaining>0?"취소":recording!=null?"정지":movie()?"녹화":"촬영");
        audio.setText(sound?"소리 켬":"무음");
        if(session!=null) session.setMetadata(new MediaMetadata.Builder()
                .putString(MediaMetadata.METADATA_KEY_TITLE,"VOX1 "+state)
                .putString(MediaMetadata.METADATA_KEY_ARTIST,"VOX CAM").build());
    }
    private void adjust(float by) {
        if(camera==null || saving) return;
        var z=camera.getCameraInfo().getZoomState().getValue();
        if(z==null) return;
        float next=Math.max(1,Math.min(z.getMaxZoomRatio(),zoom+by));
        var result=camera.getCameraControl().setZoomRatio(next);
        int current=generation;
        result.addListener(()->{
            if(current!=generation) return;
            try { result.get(); zoom=next; render(); }
            catch(Exception ex) { detail.setText("줌 변경 실패"); }
        },main);
    }
    private void flip() {
        if(!ready || camera==null || saving || remaining>0 || recording!=null) return;
        front=!front;
        zoom=1;
        bind();
    }
    private void cycle() {
        if(!ready || saving || remaining>0 || camera==null) return;
        if(recording!=null) {
            if(paused) recording.resume(); else recording.pause();
            return;
        }
        boolean wasMovie=movie();
        mode=(mode+1)%MODES.length;
        detail.setText(movie() ? "가운데 버튼으로 녹화 시작·종료" :
                mode==4 ? "줌을 적용했습니다. 가운데 버튼으로 촬영하세요." :
                mode==0 ? "가운데 버튼으로 사진 촬영" : "예약 중 가운데 버튼을 누르면 취소됩니다.");
        if(wasMovie!=movie()) bind();
        else if(mode==4) adjust(zoom>=2 ? 1-zoom : 1);
        else render();
    }
    private final Runnable countdown=new Runnable(){
        @Override public void run() {
            if(!visible || remaining==0) return;
            if(--remaining==0) capture();
            else { render(); handler.postDelayed(this,1000); }
        }
    };
    private void shoot() {
        if(!visible || saving) return;
        if(!allowed(Manifest.permission.CAMERA)) {
            requestPermissions(new String[]{Manifest.permission.CAMERA},1);
            return;
        }
        if(camera==null) { connect(); return; }
        if(!ready) return;
        if(remaining>0) {
            remaining=0;
            handler.removeCallbacks(countdown);
        } else if(recording!=null) {
            saving=true;
            recording.stop();
        } else if(movie()) record();
        else if(mode>=1 && mode<=3) {
            remaining=new int[]{0,3,5,10}[mode];
            handler.postDelayed(countdown,1000);
        } else capture();
        render();
    }
    private ContentValues file(boolean movieFile) {
        ContentValues v=new ContentValues();
        v.put(MediaStore.MediaColumns.DISPLAY_NAME,"VOX_"+System.currentTimeMillis()+(movieFile?".mp4":".jpg"));
        v.put(MediaStore.MediaColumns.MIME_TYPE,movieFile?"video/mp4":"image/jpeg");
        v.put(MediaStore.MediaColumns.RELATIVE_PATH,"DCIM/VOX CAM");
        return v;
    }
    private void capture() {
        saving=true;
        render();
        var out=new ImageCapture.OutputFileOptions.Builder(getContentResolver(),
                MediaStore.Images.Media.EXTERNAL_CONTENT_URI,file(false)).build();
        still.takePicture(out,main,new ImageCapture.OnImageSavedCallback(){
            @Override public void onImageSaved(ImageCapture.OutputFileResults results) { done(results.getSavedUri()); }
            @Override public void onError(ImageCaptureException error) { done(null); }
        });
    }
    private void record() {
        var out=new MediaStoreOutputOptions.Builder(getContentResolver(),
                MediaStore.Video.Media.EXTERNAL_CONTENT_URI).setContentValues(file(true)).build();
        try {
            var request=video.getOutput().prepareRecording(this,out);
            if(sound && checkSelfPermission(Manifest.permission.RECORD_AUDIO)==PackageManager.PERMISSION_GRANTED)
                request=request.withAudioEnabled();
            recording=request.start(main,event->{
                if(event instanceof VideoRecordEvent.Finalize end) {
                    recording=null;
                    paused=false;
                    done(end.hasError()?null:end.getOutputResults().getOutputUri());
                } else if(event instanceof VideoRecordEvent.Pause || event instanceof VideoRecordEvent.Resume) {
                    paused=event instanceof VideoRecordEvent.Pause;
                    render();
                }
            });
            detail.setText("녹화 중 왼쪽 버튼으로 일시 정지·재개");
        } catch(RuntimeException ex) { done(null); }
    }
    private void done(Uri uri) {
        saving=false;
        render();
        if(uri==null || Uri.EMPTY.equals(uri)) { detail.setText("저장 실패. 빈 공간과 권한을 확인하세요."); return; }
        detail.setText("DCIM/VOX CAM에 저장했습니다.");
        last.setOnClickListener(v->{
            try {
                startActivity(new android.content.Intent(android.content.Intent.ACTION_VIEW,uri)
                        .addFlags(android.content.Intent.FLAG_GRANT_READ_URI_PERMISSION));
            } catch(android.content.ActivityNotFoundException ex) { detail.setText("갤러리에서 확인하세요."); }
        });
        new Thread(()->{
            try {
                var bitmap=getContentResolver().loadThumbnail(uri,new android.util.Size(160,160),null);
                main.execute(()->last.setImageBitmap(bitmap));
            } catch(java.io.IOException ignored) { /* The gallery still owns the saved media. */ }
        }).start();
    }
}
