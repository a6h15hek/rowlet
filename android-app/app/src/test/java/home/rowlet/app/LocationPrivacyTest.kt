package home.rowlet.app

import home.rowlet.app.phone.LocationPrivacy
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test

class LocationPrivacyTest {
    @Test
    fun classifiesZonesWithoutExposingCoordinates() {
        assertEquals("home", LocationPrivacy.classifyZone(0.1).zone)
        assertEquals("on the way", LocationPrivacy.classifyZone(1.8).zone)
        assertEquals("away", LocationPrivacy.classifyZone(6.4).zone)
    }

    @Test
    fun acAutoOnTriggersOnceCrossingTwoKm() {
        assertTrue(LocationPrivacy.shouldTurnAcOn(prevDistanceKm = 2.4, currentDistanceKm = 1.9, triggerKm = 2.0))
        assertFalse(LocationPrivacy.shouldTurnAcOn(prevDistanceKm = 1.8, currentDistanceKm = 1.2, triggerKm = 2.0))
        assertFalse(LocationPrivacy.shouldTurnAcOn(prevDistanceKm = 5.0, currentDistanceKm = 3.0, triggerKm = 2.0))
    }

    @Test
    fun haversineReturnsReasonableDistance() {
        val d = LocationPrivacy.haversineKm(19.0760, 72.8777, 19.0940, 72.8777)
        assertTrue("expected ~2.0 km, got $d", d in 1.8..2.2)
    }
}
