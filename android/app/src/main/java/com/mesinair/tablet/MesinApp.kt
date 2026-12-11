package com.mesinair.tablet

import android.app.Application

class MesinApp : Application() {
    lateinit var machine: Machine
        private set

    override fun onCreate() {
        super.onCreate()
        machine = Machine(this)
        machine.start()
    }
}
