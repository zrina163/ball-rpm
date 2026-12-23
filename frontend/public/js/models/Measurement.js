import { Vector3 } from 'three';
import { estimateTilt, RADIANS_PER_STEP } from './rotation.js';

export class Measurement {
    constructor() {
        this.latest = null;
        this.firstTime = null;
        this.gravitySum = new Vector3();
        this.wheelAngles = [0, 0, 0];
        this.chart = [];
        this.trail = [];
        this.rows = [];
    }

    add(sample) {
        if (!sample.orientation) {
            sample.orientation = estimateTilt(this.latest, sample.gravity);
        }

        if (sample.frequencies) {
            const elapsed = this.latest ? sample.time - this.latest.time : 0;
            this.rotateWheels(sample.frequencies, Math.min(0.1, elapsed));
        } else {
            // Za BLE i CSV nemamo motorne naredbe ni centrifugalni ostatak.
            this.gravitySum.add(sample.gravity);
            sample.average = this.gravitySum.length() / (this.rows.length + 1);
        }

        if (this.firstTime === null) this.firstTime = sample.time;
        this.latest = sample;
        this.rows.push(this.toRow(sample));
        this.updateHistory(sample);
    }

    rotateWheels(frequencies, seconds) {
        frequencies.forEach((value, index) => {
            // Pragovi iz main/motors.c vrijede za animaciju, u CSV ide izvorna naredba.
            if (Math.abs(value) < 100) return;
            const limited = Math.sign(value) * Math.min(2500, Math.abs(value));
            this.wheelAngles[index] += seconds * limited * RADIANS_PER_STEP;
        });
    }

    updateHistory(sample) {
        const last = this.chart.at(-1);
        if (last && sample.time - last.time < 0.095) return;
        this.chart.push({ time: sample.time, average: sample.average });
        while (this.chart[0].time < sample.time - 60) this.chart.shift();

        // Trag je na gornjoj strani kugle, nasuprot gravitaciji.
        this.trail.push(sample.gravity.clone().multiplyScalar(-0.103));
        if (this.trail.length > 130) this.trail.shift();
    }

    toRow(sample) {
        const empty = ['', '', ''];
        return [
            sample.time, ...sample.gravity.toArray(),
            ...(sample.reference?.toArray() ?? empty), sample.average,
            ...(sample.frequencies ?? empty), sample.roll, sample.pitch, sample.yaw, sample.segment
        ].join(',');
    }

    toCsv() {
        const header = 'time_s,est_x,est_y,est_z,ref_x,ref_y,ref_z,avg_g,m1_hz,m2_hz,m3_hz,roll,pitch,yaw,segment';
        return header + '\n' + this.rows.join('\n');
    }
}
