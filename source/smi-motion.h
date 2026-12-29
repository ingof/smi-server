#ifndef SMI_MOTION_H
#define SMI_MOTION_H

/* Track direct SMI drive movements by global SMI-server drive ID. */
void smiMotionTrackDrive(int globalId, int commandCode);
void smiMotionPoll(void);
void smiMotionOnDiagnostic(int port, unsigned char ack,
                           unsigned char up, unsigned char down,
                           unsigned char stopped, unsigned char finalAck);
void smiMotionOnPosition(int port, int motorId);

#endif
