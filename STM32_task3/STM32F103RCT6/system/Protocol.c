#include "stm32f10x.h"
#include <stdio.h>
#include "Protocol.h"

/* 解析一行命令，成功返回1 */
uint8_t Protocol_Parse(char *line, ProtocolCmd_t *cmd)
{
	char *p = line;

	cmd->type = CMD_NONE;
	cmd->a = 0.0f;
	cmd->b = 0.0f;

	while (*p == ' ' || *p == '\r' || *p == '\n') p++;     // 跳过空白

	if (p[0] == '$')
	{
		switch (p[1])
		{
			case 'M': case 'm':                             // $M,油门,转向
				if (sscanf(p + 2, ",%f,%f", &cmd->a, &cmd->b) == 2)
				{
					cmd->type = CMD_REMOTE;
					return 1;
				}
				break;

			case 'G': case 'g':                             // $G,x,y
				if (sscanf(p + 2, ",%f,%f", &cmd->a, &cmd->b) == 2)
				{
					cmd->type = CMD_GOTO;
					return 1;
				}
				break;

			case 'D': case 'd':                             // $D,油门
				if (sscanf(p + 2, ",%f", &cmd->a) == 1)
				{
					cmd->type = CMD_STRAIGHT;
					return 1;
				}
				break;

			case 'P': case 'p':                             // $P,左PWM,右PWM

				if (sscanf(p + 2, ",%f,%f", &cmd->a, &cmd->b) == 2)

				{

					cmd->type = CMD_PWM;

					return 1;

				}

				break;



case 'K': case 'k':                             /* $K,角度：舵机绝对角度 0~180 */

				if (sscanf(p + 2, ",%f", &cmd->a) == 1)

				{

					cmd->type = CMD_SERVO;

					return 1;

				}

				break;



			case 'W': case 'w':                             /* $W,角度：舵机中位补偿(度) */
				if (sscanf(p + 2, ",%f", &cmd->a) == 1)
				{
					cmd->type = CMD_TRIM;
					return 1;
				}
				break;

			case 'S': case 's':                             // $S
				cmd->type = CMD_STOP;
				return 1;
		}
		return 0;
	}

/* 单字符 / 简写命令（手机串口助手直接敲） */

	switch (p[0])

	{

		case 'X': case 'x':                             /* X40 / X-30：前进/后退，转向回正 */

			if (sscanf(p + 1, "%f", &cmd->a) == 1)

			{

				cmd->type = CMD_REMOTE;

				cmd->b = 0.0f;

				return 1;

			}

			break;



		case 'F': case 'f': cmd->type = CMD_REMOTE; cmd->a = 60.0f;  cmd->b = 0.0f;  return 1;

		case 'B': case 'b': cmd->type = CMD_REMOTE; cmd->a = -40.0f; cmd->b = 0.0f;  return 1;

		case 'L': case 'l': cmd->type = CMD_STEER;  cmd->a = -100.0f; return 1;   /* 原地左打舵 */

		case 'R': case 'r': cmd->type = CMD_STEER;  cmd->a =  100.0f; return 1;   /* 原地右打舵 */

		case 'C': case 'c': cmd->type = CMD_STEER;  cmd->a =  0.0f;   return 1;   /* 舵机回正 */

		case 'V': case 'v': cmd->type = CMD_VERSION; return 1;                    /* 查询版本 */

		case 'S': case 's': cmd->type = CMD_STOP;    return 1;

	}

	return 0;

}

/* 拼一帧回传数据 */
void Protocol_BuildTelemetry(char *buf, uint8_t mode, uint8_t running,
                             float x, float y, float yaw,
                             float pitch, float roll,
                             float speed, float servo,
                             float targetX, float targetY)
{
	sprintf(buf, "$T,%d,%d,%.1f,%.1f,%.1f,%.1f,%.1f,%.1f,%.1f,%.1f,%.1f\r\n",
	        mode, running, x, y, yaw, pitch, roll, speed, servo, targetX, targetY);
}
