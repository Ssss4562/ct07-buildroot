package ct07.split;

import android.app.Activity;
import android.content.Context;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.os.Bundle;
import android.view.KeyEvent;
import android.view.View;
import android.view.MotionEvent;

public final class Main extends Activity {
    private Bill bill;
    @Override
    public void onCreate(Bundle state) {
        super.onCreate(state);
        bill = new Bill(this);
        setContentView(bill);
    }
    @Override
    public boolean onKeyDown(int code, KeyEvent event) {
        if (bill.key(code)) {
            bill.invalidate();
            return true;
        }
        return super.onKeyDown(code, event);
    }
    static final class Bill extends View {
        int amount, people = 2, tip;
        final Paint paint = new Paint(Paint.ANTI_ALIAS_FLAG);
        Bill(Context context) { super(context); }

        float startX, startY;
        @Override
        public boolean onTouchEvent(MotionEvent event) {
            float x = 240 * event.getX() / getWidth(), y = 320 * event.getY() / getHeight();
            if (event.getAction() == MotionEvent.ACTION_DOWN) {
                startX = x;
                startY = y;
            } else if (event.getAction() == MotionEvent.ACTION_UP) {
                float dx = x - startX, dy = y - startY;
                if (Math.max(Math.abs(dx), Math.abs(dy)) > 20) {
                    if (Math.abs(dx) > Math.abs(dy))
                        key(dx > 0 ? KeyEvent.KEYCODE_DPAD_RIGHT : KeyEvent.KEYCODE_DPAD_LEFT);
                    else
                        key(dy > 0 ? KeyEvent.KEYCODE_DPAD_DOWN : KeyEvent.KEYCODE_DPAD_UP);
                } else if (y >= 122 && y < 162) {
                    key(x >= 120 ? KeyEvent.KEYCODE_DPAD_RIGHT : KeyEvent.KEYCODE_DPAD_LEFT);
                } else if (y >= 162 && y < 201) {
                    key(x < 193 ? KeyEvent.KEYCODE_DPAD_UP : KeyEvent.KEYCODE_DPAD_DOWN);
                } else if (y >= 280) {
                    key(x < 120 ? KeyEvent.KEYCODE_STAR : KeyEvent.KEYCODE_DEL);
                }
                invalidate();
            }
            return true;
        }

        boolean key(int code) {
            if (code >= KeyEvent.KEYCODE_0 && code <= KeyEvent.KEYCODE_9) {
                if (amount < 100000)
                    amount = amount * 10 + code - KeyEvent.KEYCODE_0;
            } else
                switch (code) {
                case KeyEvent.KEYCODE_DPAD_LEFT:
                    people = Math.max(1, people - 1);
                    break;
                case KeyEvent.KEYCODE_DPAD_RIGHT:
                    people = Math.min(99, people + 1);
                    break;
                case KeyEvent.KEYCODE_DPAD_UP:
                    tip = Math.min(50, tip + 5);
                    break;
                case KeyEvent.KEYCODE_DPAD_DOWN:
                    tip = Math.max(0, tip - 5);
                    break;
                case KeyEvent.KEYCODE_DEL:
                    amount /= 10;
                    break;
                case KeyEvent.KEYCODE_STAR:
                    amount = tip = 0;
                    people = 2;
                    break;
                default:
                    return false;
                }
            return true;
        }
        void text(Canvas c, String label, int x, int y, int size, int color, Paint.Align align) {
            paint.setTextSize(size);
            paint.setTextAlign(align);
            paint.setColor(color);
            c.drawText(label, x, y, paint);
        }
        @Override
        protected void onDraw(Canvas c) {
            final int light = 0xfff3fcff, muted = 0xffabcdcf, green = 0xff8ef7c2;
            final Paint.Align left = Paint.Align.LEFT, right = Paint.Align.RIGHT;
            c.save();
            c.scale(getWidth() / 240f, getHeight() / 320f);
            c.drawColor(0xff102134);
            text(c, "Счёт на всех", 14, 29, 21, light, left);
            text(c, "APK", 226, 27, 13, green, right);
            paint.setColor(0xff20394e);
            c.drawRoundRect(10, 44, 230, 121, 10, 10, paint);
            text(c, "Сумма в рублях", 21, 65, 15, muted, left);
            text(c, amount + " ₽", 217, 107, 36, light, right);
            text(c, "Человек", 15, 151, 18, light, left);
            text(c, "‹", 162, 151, 22, green, Paint.Align.CENTER);
            text(c, "" + people, 193, 151, 20, green, Paint.Align.CENTER);
            text(c, "›", 221, 151, 22, green, Paint.Align.CENTER);
            text(c, "Чаевые", 15, 181, 18, light, left);
            text(c, tip + "%", 193, 181, 18, green, Paint.Align.CENTER);
            paint.setStrokeWidth(2);
            c.drawLine(157, 178, 162, 172, paint);
            c.drawLine(162, 172, 167, 178, paint);
            c.drawLine(216, 172, 221, 178, paint);
            c.drawLine(221, 178, 226, 172, paint);
            paint.setColor(green);
            c.drawRoundRect(10, 201, 230, 278, 10, 10, paint);
            int cents = (amount * (100 + tip) + people / 2) / people;
            String value = cents / 100 + "," + (cents % 100 < 10 ? "0" : "") + cents % 100;
            text(c, "С каждого", 21, 223, 16, 0xff18503f, left);
            text(c, value + " ₽", 217, 261, value.length() > 9 ? 27 : 32, 0xff0a342a, right);
            text(c, "*  Сброс", 14, 305, 15, muted, left);
            text(c, "Стереть", 226, 305, 15, light, right);
            c.restore();
        }
    }
}
